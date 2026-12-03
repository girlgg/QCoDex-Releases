// Native local-layer COLOR selector; independent of storage and mother ID.
// The provider supplies ARGB-decoded lanes and current file controls.
float qcm_layer_color(float4 color,uint flags,uint layer) {
    uint selector=(flags>>4u)&7u;if(selector==4u)selector=layer;
    switch(selector){case 0u:return color.x;case 1u:return color.y;case 2u:return color.z;case 3u:return color.w;default:return 1.0;}
}
