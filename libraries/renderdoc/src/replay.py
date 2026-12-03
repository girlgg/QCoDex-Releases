"""RenderDoc module implementation, hosted by the selected qrenderdoc --python."""
import json
import os
import struct
import sys
import traceback


def main():
    # Read the output destination before importing the installation-specific module,
    # so even an embedded-module failure can publish a useful error report.
    with open(os.environ["QCODEX_RENDERDOC_REPLAY_REQUEST"], encoding="utf-8") as source:
        request = json.load(source)
    output = request["output"]
    runtime = {"python": sys.version, "architecture": str(struct.calcsize("P") * 8) + "bit",
               "host": "qrenderdoc-embedded"}
    result = {"schema": "qcodex.renderdoc-replay/1", "status": "error", "runtime": runtime}
    capture = controller = rd = None
    try:
        import renderdoc as rd
        runtime.update(module=str(getattr(rd, "__file__", "embedded")), renderdoc=rd.GetVersionString())
        capture = rd.OpenCaptureFile()
        status = capture.OpenFile(request["capture"], "", None)
        if status != rd.ResultCode.Succeeded:
            raise RuntimeError("OpenFile: " + str(status))
        if capture.LocalReplaySupport() == rd.ReplaySupport.Unsupported:
            raise RuntimeError("Local replay is unsupported for this capture")
        status, controller = capture.OpenCapture(rd.ReplayOptions(), None)
        if status != rd.ResultCode.Succeeded:
            raise RuntimeError("OpenCapture: " + str(status))
        structured = controller.GetStructuredFile()
        # The SDK already owns the complete action tree. Retain at most limit
        # encoded rows; still walk every node to count and locate events exactly.
        limit = request.get("limit", 512)
        requested_event = request.get("event")
        action_count = 0
        last_event = last_draw = 0
        found_event = False
        actions = []
        stack = [(iter(controller.GetRootActions()), 0)]
        while stack:
            nodes, parent = stack[-1]
            action = next(nodes, None)
            if action is None:
                stack.pop()
                continue
            action_count += 1
            last_event = action.eventId
            found_event = found_event or requested_event == action.eventId
            if action.flags & (rd.ActionFlags.Drawcall | rd.ActionFlags.Dispatch):
                last_draw = action.eventId
            if len(actions) < limit:
                actions.append({"eventId": action.eventId, "actionId": action.actionId,
                                "parentEvent": parent, "name": action.GetName(structured),
                                "flags": str(action.flags), "indices": action.numIndices,
                                "instances": action.numInstances})
            if action.children:
                stack.append((iter(action.children), action.eventId))
        event = requested_event if requested_event is not None else last_draw or last_event
        if (requested_event is not None and not found_event) or not action_count:
            raise RuntimeError("Requested action event is absent: " + str(event))
        controller.SetFrameEvent(event, True)
        state = controller.GetPipelineState()
        shaders = [{"stage": str(stage), "resource": str(state.GetShader(stage))}
                   for stage in (rd.ShaderStage.Vertex, rd.ShaderStage.Fragment, rd.ShaderStage.Compute)]
        pipeline = {"eventId": event, "shaders": shaders}
        for method, key in (("GetGraphicsPipelineObject", "graphics"), ("GetComputePipelineObject", "compute")):
            if hasattr(state, method):
                pipeline[key] = str(getattr(state, method)())
        textures = controller.GetTextures()
        texture_rows = [{"resource": str(t.resourceId), "width": t.width, "height": t.height,
                         "depth": t.depth, "arrays": t.arraysize, "mips": t.mips,
                         "samples": t.msSamp, "format": t.format.Name(), "flags": str(t.creationFlags)}
                        for t in textures[:limit]]
        wanted = {row["resource"] for row in texture_rows}
        names = {str(r.resourceId): r.name for r in controller.GetResources() if str(r.resourceId) in wanted}
        for row in texture_rows:
            row["name"] = names.get(row["resource"], "")
        result.update(status="ok", actionCount=action_count, actions=actions,
                      actionsTruncated=action_count > limit, textureCount=len(textures),
                      textures=texture_rows, texturesTruncated=len(textures) > limit,
                      pipeline=pipeline, capture=request["capture"])
    except Exception as error:
        result.update(status="error", code="replay_error", message=str(error), traceback=traceback.format_exc())
    finally:
        # Shutdown in dependency order, even if an earlier shutdown raises. Report
        # cleanup failures before publication instead of returning a false success.
        for resource in (controller, capture):
            if resource is not None:
                try:
                    resource.Shutdown()
                except Exception as error:
                    result.update(status="error", code="replay_cleanup_error", message=str(error),
                                  traceback=traceback.format_exc())
        if rd is not None:
            try:
                rd.ShutdownReplay()
            except Exception as error:
                result.update(status="error", code="replay_cleanup_error", message=str(error),
                              traceback=traceback.format_exc())
    with open(output + ".pending", "x", encoding="utf-8") as destination:
        json.dump(result, destination, ensure_ascii=False, indent=2)
        destination.flush()
        os.fsync(destination.fileno())
    os.rename(output + ".pending", output)
    return 0 if result["status"] == "ok" else 1


exit_code = 1
try:
    exit_code = main()
except Exception:
    traceback.print_exc()
finally:
    # All replay resources are explicitly closed before publication. Exit before
    # qrenderdoc saves UI configuration: Windows Qt known-folder lookup ignores
    # APPDATA overrides and would otherwise modify the user's real configuration.
    sys.stdout.flush()
    sys.stderr.flush()
    os._exit(exit_code)
