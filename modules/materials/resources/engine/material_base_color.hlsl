// 只显示已声明的底色 RGB，保留原图采样；不代替原生高光、遮罩或透明语义。
UnlitAttributes evaluate_material(Surface s) {
    UnlitAttributes result;
    result.color = sample_color(s.uv).rgb;
    result.opacity = 1.0;
    return result;
}
