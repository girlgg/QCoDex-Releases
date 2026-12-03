typedef MaterialSurfaceResponse MaterialAttributes;
float engine_opacity(MaterialAttributes a){return a.opacity;}
MaterialSurfaceResponse engine_response(Surface s,MaterialAttributes a){return a;}
float3 engine_debug(Surface s,MaterialAttributes a,float mode){
    if(mode==1)return a.diffuse;if(mode==2)return normalize(a.normal)*0.5+0.5;
    if(mode==3)return a.roughness;if(mode==4)return a.f0;if(mode==5)return a.occlusion;return a.emission;
}
float3 engine_shade(Surface s,MaterialAttributes a,bool scene){return material_surface_lighting(s.world_position,s.view_dir,a);}
uint engine_coverage(float opacity,float dx,float dy,float cutoff){return opacity>=cutoff?0xffffffffu:0u;}

bool engine_deferred_compatible(Surface s,MaterialAttributes a){return true;}
