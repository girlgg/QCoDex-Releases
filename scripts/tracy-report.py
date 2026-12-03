#!/usr/bin/env python3
"""Tracy v0.14.1 官方逐次 CSV 的离线 Markdown 转换；不解析 .tracy。"""
import argparse
import csv
import json
import math
import os
from pathlib import Path
import statistics
import subprocess
import tempfile


def publish(path, writer):
    """同目录临时文件完成后，以不覆盖新目标的方式发布。"""
    fd, temporary = tempfile.mkstemp(prefix='.tracy-', dir=path.parent)
    try:
        with os.fdopen(fd, 'wb') as stream:
            writer(stream)
            stream.flush()
            os.fsync(stream.fileno())
        os.link(temporary, path)
    finally:
        os.unlink(temporary)


def table(lines, headings, rows):
    lines.append('| ' + ' | '.join(headings) + ' |')
    lines.append('| ' + ' | '.join('---' for _ in headings) + ' |')
    for row in rows:
        lines.append('| ' + ' | '.join(str(v).replace('|', '&#124;').replace('\n', ' ') for v in row) + ' |')
    lines.append('')


def percentile(values, fraction):
    values = sorted(values)
    return values[max(0, math.ceil(len(values) * fraction) - 1)]


def distribution(values):
    return [len(values), *(f'{v / 1e6:.6f}' for v in
            [sum(values), statistics.mean(values), max(values),
             percentile(values, .5), percentile(values, .95), percentile(values, .99)])]


def read_csv(path):
    # Official exporter joins fields without CSV quoting. A tab delimiter avoids
    # commas in source paths; QCoDex zone context uses hex strings, no tabs.
    with path.open(encoding='utf-8-sig', newline='') as stream:
        return list(csv.DictReader(stream, delimiter='\t'))


def cpu_events(rows):
    return [r for r in rows if r.get('exec_time_ns') and int(r['exec_time_ns']) >= 0]


def context(value):
    result = {}
    for item in value.split(';'):
        if '=' in item:
            key, data = item.split('=', 1)
            if key in ('task', 'document'):
                data = bytes.fromhex(data).decode('utf-8')
            result[key] = data
    return result


def convert(directory, metadata):
    inclusive_rows = read_csv(directory / 'cpu.csv')
    inclusive = cpu_events(inclusive_rows)
    own = cpu_events(read_csv(directory / 'cpu-self.csv'))
    self_times = {(r['src_file'], r['src_line'], r['thread'], r['ns_since_start']): int(r['exec_time_ns']) for r in own}
    groups = {}
    slow = []
    for event in inclusive:
        key = (event['name'], event['src_file'], event['src_line'])
        values, self_values = groups.setdefault(key, ([], []))
        elapsed = int(event['exec_time_ns'])
        values.append(elapsed)
        identity = (event['src_file'], event['src_line'], event['thread'], event['ns_since_start'])
        if identity not in self_times:
            raise ValueError('CPU inclusive/self exports do not describe the same events')
        self_values.append(self_times[identity])
        slow.append((elapsed, event))
    lines = ['# QCoDex Tracy 测量报告', '', f"采集身份：`{metadata['session_id']}`；Tracy `0.14.1`。", '',
             f"产品：`{metadata.get('version', '')}`；修订：`{metadata.get('revision', '')}`；构建：`{metadata.get('build_configuration', '')}`。", '',
             f"标签：{metadata.get('label', '')}；测量区间：{metadata['started_utc']} → {metadata['stopped_utc']}；墙钟 {metadata['wall_ms']:.3f} ms。", '',
             'CPU Scope 是 elapsed，self 排除同步子作用域；不是 OS CPU 占用。嵌套及多线程总耗时不能作为单个墙钟占比。', '',
             '区间可包含初始化；Vulkan::TracyInitializeQueueIdle 单列初始化同步耗时，未明确暖机的采集不称作稳态性能。GPU 未校准跨时钟，不据 CSV 开始时间与 CPU 对齐；多队列时间不能相加当作一帧。', '',
             '分位数使用逐次完整事件的 nearest-rank；未结束/缺失事件不补零。窗口 frameSwapped、GPU 执行时间和离屏吞吐分别解释。', '',
             '## CPU 热点', '']
    headings = ['作用域 / 来源', '次数', 'inclusive 总 ms', '平均 ms', '最大 ms', 'p50 ms', 'p95 ms', 'p99 ms', 'self 总 ms', 'self 平均 ms', 'self 最大 ms']
    table(lines, headings, [[f'{k[0]} ({k[1]}:{k[2]})', *distribution(v),
                            *(f'{x / 1e6:.6f}' for x in [sum(s), statistics.mean(s), max(s)])]
                           for k, (v, s) in sorted(groups.items(), key=lambda item: sum(item[1][1]), reverse=True)])
    if not groups:
        lines += ['未采得完整 CPU 作用域。', '']
    lines += ['## 慢调用（最多 20 次）', '']
    table(lines, ['作用域', 'elapsed ms', '线程', '采集时钟 ns', '上下文'],
          [[r['name'], f'{elapsed / 1e6:.6f}', r['thread'], r['ns_since_start'],
            json.dumps(context(r.get('value', '')), ensure_ascii=False)] for elapsed, r in sorted(slow, key=lambda x: x[0], reverse=True)[:20]])
    gpu = read_csv(directory / 'gpu.csv')
    stages = {}
    for row in gpu:
        duration = int(row['GPU execution time'])
        if duration >= 0:
            stages.setdefault(row['name'], []).append(duration)
    lines += ['## Vulkan GPU 阶段', '',
              '阶段名中的 context / queue 属于原生 Context 声明；默认官方 GPU CSV 不包含逐次帧/文档关联，这些关联在原始 .tracy 和消息 CSV 中保留，报告不猜配对。', '']
    if stages:
        table(lines, ['阶段 / context / queue', '次数', '总 ms', '平均 ms', '最大 ms', 'p50 ms', 'p95 ms', 'p99 ms'],
              [[key, *distribution(values)] for key, values in sorted(stages.items())])
    else:
        lines += ['未采得完整 GPU 区间。', '']
    plots = {}
    for row in inclusive_rows:
        if not row.get('exec_time_ns') and row.get('value'):
            plots.setdefault(row['name'], []).append(float(row['value']))
    frames = {name: values for name, values in plots.items() if name.endswith('Window::FrameSwapped')}
    lines += ['## 实际窗口换帧', '']
    if frames:
        table(lines, ['窗口指标', '次数', '总 ms', '平均 ms', '最大 ms', 'p50 ms', 'p95 ms', 'p99 ms'],
              [[key, *distribution(values)] for key, values in frames.items()])
    else:
        lines += ['本次没有实际窗口 frameSwapped 间隔；不推导桌面 FPS。', '']
    lines += ['## 计数与产品时长采样', '', 'COUNT Plot 为每个固定埋点在本次采集的累计值；QUEUE Plot 为实际产品时长 ns。不能把累计曲线当作瞬时速率。', '']
    table(lines, ['曲线', '样本数', '最后值'], [[k, len(v), v[-1]] for k, v in plots.items() if k not in frames])
    messages = read_csv(directory / 'messages.csv')
    marks = [r for r in messages if r.get('MessageName', '').startswith('RenderDoc ')]
    lines += ['## RenderDoc 捕获', '']
    if marks:
        lines += ['采得捕获标记；捕获区间会扰动性能。测量不会触发 RenderDoc 捕获。', '']
        table(lines, ['标记 / 上下文', '采集时钟 ns'], [[r['MessageName'], r['total_ns']] for r in marks])
    else:
        lines += ['本次未采得 RenderDoc 捕获标记。', '']
    lines += ['## 产物与限制', '',
              '原始 `capture.tracy`；官方逐次 `cpu.csv`、`cpu-self.csv`、`gpu.csv`、`messages.csv`（制表符分隔）；本报告；小型 `metadata.json`。', '',
              '官方 CSV 不是完整采集数据。任务、文档和帧身份保留在 CPU zone text；GPU 阶段保留 context/queue，详细关联标记在消息中。', '',
              '会话停止先关闭新埋点，等待已开始 CPU 作用域结束，再断开 collector 并检查文件完成；GPU 只回收可用查询，未退休结果不会伪造为零。', '',
              '附加配置：`' + json.dumps(metadata.get('configuration', {}), ensure_ascii=False) + '`', '']
    return '\n'.join(lines).encode('utf-8')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--directory', type=Path, required=True)
    parser.add_argument('--tools', type=Path, required=True)
    parser.add_argument('--result', type=Path, required=True)
    args = parser.parse_args()
    args.tools = args.tools.resolve()
    if args.result.exists():
        parser.error('--result requires a new file')
    artifacts = []
    failure = None
    try:
        directory = args.directory.resolve()
        capture = directory / 'capture.tracy'
        if not capture.is_file() or capture.stat().st_size == 0:
            raise ValueError('Completed capture.tracy is unavailable')
        metadata = json.loads((directory / 'metadata.json').read_text(encoding='utf-8'))
        for name, options in [('cpu.csv', ['-u', '-p']), ('cpu-self.csv', ['-u', '-e']),
                              ('gpu.csv', ['-g']), ('messages.csv', ['-m'])]:
            path = directory / name
            def export(stream, options=options):
                process = subprocess.run([str(args.tools / 'tracy-csvexport.exe'), *options, '-s', '\t', 'capture.tracy'],
                                         stdout=stream, stderr=subprocess.PIPE, timeout=120, cwd=directory,
                                         creationflags=subprocess.CREATE_NO_WINDOW if os.name == 'nt' else 0)
                if process.returncode:
                    raise RuntimeError(f'csvexport {options}: {process.returncode}: {process.stderr.decode("utf-8", "replace")}')
            publish(path, export)
            artifacts.append({'type': 'tracy_csv', 'path': str(path)})
        markdown = convert(directory, metadata)
        path = directory / 'report.md'
        publish(path, lambda stream: stream.write(markdown))
        artifacts.append({'type': 'measurement_markdown', 'path': str(path)})
    except Exception as error:
        failure = {'code': 'measurement_export_failed', 'message': str(error)}
    result_bytes = json.dumps({'artifacts': artifacts, 'failure': failure}).encode('utf-8')
    publish(args.result.resolve(), lambda stream: stream.write(result_bytes))
    return 1 if failure else 0


if __name__ == '__main__':
    raise SystemExit(main())
