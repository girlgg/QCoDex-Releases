// requires: qcm_fc_light_primitives
struct qcm_FcPrimitiveInputs {
    float3 fields8_12_16;float4 field32;float4 field48;
    float4 geometry0;uint2 geometry16;float3 scene7;float4 scene8;uint3 gate;
};
qcm_FcPrimitiveInputs qcm_FcPrimitiveInputs_make(float3 fields8_12_16, float4 field32, float4 field48, float4 geometry0, uint2 geometry16, float3 scene7, float4 scene8, uint3 gate) { qcm_FcPrimitiveInputs result_struct = {fields8_12_16, field32, field48, geometry0, geometry16, scene7, scene8, gate}; return result_struct; }struct qcm_FcPrimitiveColour {
    float3 extra_emission;float3 diffuse;float3 specular;
    float3 transmission;float medium_weight;uint computed;uint issues;
};// PS11247..11643, before first/direct light. Native t11/t9 records are unqualified;
// authored origin1 supplies their original fields, not accumulated material colour.
qcm_FcPrimitiveColour qcm_fc_prior_primitive(qcm_FcPrimitiveInputs p, float3 position, float3 camera, float3 raw_n, float ndv, float ndv_dx, float ndv_dy, qcm_FcLocal local, qcm_FcSplit split, qcm_FcShMaterial prior, qcm_FcLobe lobe, float source_exp, float coverage, uint prefix_y) {
    qcm_FcPrimitiveColour r = (qcm_FcPrimitiveColour)0;
    r.issues=qcm_fc_gate(p.gate,1u)|local.issues|split.issues|prior.issues|lobe.issues;
    if (local.computed!=1u||split.computed!=1u||prior.computed!=1u||lobe.computed!=1u) {r.issues=r.issues|qcm_fc_MISSING;}
    if (r.issues!=0u) {return r;}
    if (!qcm_fc_finite3(p.fields8_12_16)||!qcm_fc_finite4(p.field32)||!qcm_fc_finite4(p.field48)
        ||!qcm_fc_finite4(p.geometry0)||!qcm_fc_finite3(p.scene7)||!qcm_fc_finite4(p.scene8)
        ||!qcm_fc_finite3(position)||!qcm_fc_finite3(camera)||!qcm_fc_finite3(raw_n)
        ||!qcm_fc_finite(ndv)||!qcm_fc_finite(ndv_dx)||!qcm_fc_finite(ndv_dy)||!qcm_fc_finite(source_exp)||!qcm_fc_finite(coverage)) {r.issues=qcm_fc_NONFINITE;return r;}
    if (p.geometry0.w<=0.0||ndv<0.0||ndv>1.0) {r.issues=qcm_fc_DOMAIN;return r;}
    uint v9720 = p.geometry16.x&2097151u;precise float v9721 = float(v9720);
    uint v9722 = p.geometry16.x>>21u;uint v9723 = p.geometry16.y<<11u;uint v9724 = v9723&2095104u;uint v9725 = v9724|v9722;precise float v9726 = float(v9725);
    uint v9727 = p.geometry16.y>>10u;uint v9728 = v9727&2097151u;precise float v9729 = float(v9728);
    precise float v9730 = v9721/2097151.0;precise float v9731 = v9726/2097151.0;precise float v9732 = v9729/2097151.0;
    precise float3 v9733_35 = float3(v9730, v9731, v9732)*2.0;precise float3 v9736_38 = v9733_35+((float3)(-1.0));
    precise float3 v9739_41 = p.geometry0.w*v9736_38;precise float3 v9742_44 = p.geometry0.xyz+v9739_41;
    precise float3 v9749_51 = v9742_44-camera;precise float3 camera_relative_position = position-camera;
    precise float3 v9752_54 = v9749_51-camera_relative_position;
    precise float v9755 = v9752_54.x*v9752_54.x;precise float v9756 = v9752_54.y*v9752_54.y;precise float v9757 = v9756+v9755;
    precise float v9758 = v9752_54.z*v9752_54.z;precise float v9759 = v9757+v9758;precise float v9760 = sqrt(v9759);
    precise float v9761 = p.geometry0.w*2.0;precise float v9762 = v9760/v9761;precise float v9763 = 1.0-v9762;precise float v9764 = qcm_fc_lc_sat(v9763);
    precise float v9767 = p.scene8.x*v9764;precise float v9769 = v9767+p.scene8.y;precise float v9770 = qcm_fc_lc_sat(v9769);
    precise float v9771 = dot(float3(0.0, 0.0, 1.0),raw_n);precise float v9773 = v9771*p.scene8.z;precise float v9775 = v9773+p.scene8.w;precise float v9776 = qcm_fc_lc_sat(v9775);
    precise float v9777 = v9776*v9770;precise float v9778 = v9777*p.fields8_12_16.x;precise float v9779 = v9777*p.fields8_12_16.z;
    precise float v9780 = dot(split.cd,float3(qcm_fc_lc_c(0x3e59b3d0u), qcm_fc_lc_c(0x3f371759u), qcm_fc_lc_c(0x3d93dd98u)));
    precise float3 v9791_93 = ((float3)(1.0));
    if (v9780>qcm_fc_lc_c(0x33ff8cf1u)) {
        precise float v9783 = 1.0/v9780;precise float3 v9784_86 = v9783*split.cd;v9791_93=clamp(v9784_86,((float3)(0.0)),((float3)(1.0)));
    }
    precise float3 v9794_96 = p.field32.xyz-v9791_93;precise float3 v9797_99 = v9794_96*p.field32.w;precise float3 v9800_02 = v9797_99+v9791_93;
    precise float v9805 = ndv_dx*ndv_dx;precise float v9806 = ndv_dy*ndv_dy;precise float v9807 = v9806+v9805;precise float v9808 = sqrt(v9807);
    precise float v9809 = max(v9808,p.fields8_12_16.y);precise float v9810 = qcm_fc_lc_sat(v9809);
    precise float v9814 = p.scene7.z-p.scene7.y;precise float v9815 = v9814*v9810;precise float v9816 = v9815+p.scene7.y;
    precise float v9817 = v9816*4.0;precise float v9818 = 5.0-v9817;precise float v9819 = 1.0-ndv;
    precise float v9820 = v9816*qcm_fc_lc_c(0x4f7dfc4au);precise float v9821 = v9820+qcm_fc_lc_c(0xcf7dfc4au);
    int v9822 = asint(v9819);precise float v9823 = float(v9822);precise float v9824 = v9818*v9823;precise float v9825 = v9821+v9824;
    if (!qcm_fc_finite(v9825)||v9825< -2147483648.0||v9825>=2147483648.0) {r.issues=qcm_fc_DOMAIN;return r;}
    int v9826 = int(v9825);precise float v9827 = asfloat(v9826);precise float v9828 = qcm_fc_lc_sat(v9827);
    precise float3 v9830_32 = ((float3)(1.0))-prior.diffuse;precise float3 v9833_35 = p.scene7.x*v9830_32;precise float3 v9836_38 = v9833_35+prior.diffuse;
    precise float v9839 = v9778*v9828;precise float3 v9840_44 = v9839*v9800_02;precise float3 v9841_45 = v9840_44*v9836_38;
    // Actual admitted first-layer FLAGS9 clear gives original incoming E3723..5=0.
    precise float3 v9846_48 = v9841_45+((float3)(0.0));
    precise float v9849 = ndv*0.5;precise float v9850 = v9849+0.5;precise float v9851 = source_exp*source_exp;
    int v9852 = asint(v9850);int v9853 = v9852>>1;int v9854 = v9853+532487669;precise float v9855 = asfloat(v9854);
    precise float v9856 = source_exp*qcm_fc_lc_c(0x3fcccccdu);precise float v9857 = 1.25-v9856;
    precise float v9858 = source_exp*qcm_fc_lc_c(0x3e4ccccdu);precise float v9859 = qcm_fc_lc_c(0x3f0ccccdu)-v9858;precise float v9860 = max(v9859,v9857);
    precise float v9861 = v9851*4.0;precise float v9862 = min(v9861,1.0);precise float v9863 = v9862+v9855;precise float v9864 = v9863*v9860;
    precise float v9865 = v9855+qcm_fc_lc_c(0x3ccccccdu);
    if (!qcm_fc_finite(v9865)||v9865<=0.0) {r.issues=qcm_fc_DOMAIN;return r;}
    precise float v9866 = v9864/v9865;precise float v9867 = v9866*v9850;
    precise float v9868 = v9823*5.0;precise float v9869 = v9868+qcm_fc_lc_c(0xcf7dfc4au);
    if (!qcm_fc_finite(v9869)||v9869< -2147483648.0||v9869>=2147483648.0) {r.issues=qcm_fc_DOMAIN;return r;}
    int v9870 = int(v9869);precise float v9871 = asfloat(v9870);precise float v9872 = qcm_fc_lc_sat(v9871);
    precise float v9873 = 1.0-v9872;precise float v9874 = v9873*qcm_fc_lc_c(0x3f866666u);precise float v9875 = v9867-v9874;precise float v9876 = v9875*source_exp;
    precise float v9877 = v9851*qcm_fc_lc_c(0x3ec28f5cu);precise float v9878 = v9874+v9877;precise float v9879 = v9878+v9876;
    precise float v9880 = 1.0-v9879;precise float v9881 = v9880*local.auxiliary;precise float v9882 = v9881+v9879;
    precise float v9891 = 0.0;
    if (local.side_scalar>0.0) {
        precise float v9885 = ndv*qcm_fc_lc_c(0x3f630ea2u);precise float v9886 = v9885+qcm_fc_lc_c(0x3d090258u);
        precise float v9887 = v9886*ndv;precise float v9888 = v9887+qcm_fc_lc_c(0x3c98a28eu);v9891=v9888*local.side_scalar;
    }
    precise float3 v9892_94 = p.field48.xyz+((float3)(-1.0));precise float3 v9895_97 = v9892_94*p.field48.w;precise float3 v9898_9900 = v9895_97+((float3)(1.0));
    precise float v9901 = v9779+1.0;precise float3 v9902_04 = v9901*v9898_9900;precise float3 v9905_07 = ((float3)(1.0))-v9902_04;
    precise float3 v9908_10 = p.scene7.x*v9905_07;precise float3 v9911_13 = v9908_10+v9902_04;
    precise float v9914 = p.scene7.x*v9779;precise float3 v9915_17 = v9914*v9898_9900;
    precise float3 v9918_20 = prior.diffuse-prior.specular;precise float3 v9921_23 = v9918_20*local.extra_amount;precise float3 v9924_26 = v9921_23+prior.specular;
    precise float v9927 = local.extra_amount*4.0;precise float v9928 = 5.0-v9927;
    precise float v9929 = local.extra_amount*qcm_fc_lc_c(0x4f7dfc4au);precise float v9930 = v9929+qcm_fc_lc_c(0xcf7dfc4au);
    precise float v9931 = v9823*v9928;precise float v9932 = v9930+v9931;
    if (!qcm_fc_finite(v9932)||v9932< -2147483648.0||v9932>=2147483648.0) {r.issues=qcm_fc_DOMAIN;return r;}
    int v9933 = int(v9932);precise float v9934 = asfloat(v9933);precise float v9935 = qcm_fc_lc_sat(v9934);precise float v9936 = v9935*local.amount;
    precise float3 v9937_41 = v9924_26*local.relative_rgb;precise float3 v9938_42 = v9937_41*v9936;
    precise float v9943 = 1.0-v9936;precise float v9944 = v9943*lobe.escape;
    precise float3 v9945_47 = v9882*v9911_13;precise float3 v9948_50 = ((float3)(v9891))+v9945_47;
    precise float3 v9951_53 = v9948_50*prior.diffuse;precise float3 v9954_56 = v9951_53*v9944;precise float3 v9957_59 = v9954_56+v9915_17;
    precise float3 v9980_82 = split.tx;
    if (qcm_fc_bit(prefix_y,22u)) {
        precise float v9965 = max(ndv,qcm_fc_lc_c(0x3a83126fu));precise float v9966 = 1.0/v9965;
        if (!qcm_fc_finite(v9966)||v9966<=0.0) {r.issues=qcm_fc_DOMAIN;return r;}
        qcm_FcLogReferenceValue v9967 = qcm_fc_lr_log(split.tx.r);qcm_FcLogReferenceValue v9968 = qcm_fc_lr_log(split.tx.g);qcm_FcLogReferenceValue v9969 = qcm_fc_lr_log(split.tx.b);
        qcm_FcLogReferenceValue v9970 = qcm_fc_lr_multiply(v9967,v9966,true);qcm_FcLogReferenceValue v9971 = qcm_fc_lr_multiply(v9968,v9966,true);qcm_FcLogReferenceValue v9972 = qcm_fc_lr_multiply(v9969,v9966,true);
        qcm_FcLogReferenceValue v9973 = qcm_fc_lr_exp(v9970);qcm_FcLogReferenceValue v9974 = qcm_fc_lr_exp(v9971);qcm_FcLogReferenceValue v9975 = qcm_fc_lr_exp(v9972);
        r.issues=v9973.issues|v9974.issues|v9975.issues;if (r.issues!=0u) {return r;}
        v9980_82=max(float3(v9973.value, v9974.value, v9975.value),((float3)(0.0)));
    }
    precise float3 v9983_85 = v9980_82*v9944;precise float3 v9986_88 = v9983_85+((float3)(-1.0));
    precise float3 v9989_91 = v9986_88*coverage;precise float3 v9992_94 = v9989_91+((float3)(1.0));
    precise float3 v9995_9999 = prior.specular*lobe.value;precise float3 v9996_10000 = v9995_9999*v9943;precise float3 v10001_03 = v9996_10000+v9938_42;
    precise float3 v10004_06 = lobe.multiscatter*split.f0;precise float3 v10007_09 = v10004_06+((float3)(1.0));precise float3 v10010_12 = v10001_03*v10007_09;
    precise float3 v10013_15 = v9957_59*coverage;
    precise float3 v10016_20 = v9846_48+v10010_12;precise float3 v10017_21 = v10016_20*coverage;
    precise float v10040 = 1.0;
    if (qcm_fc_bit(prefix_y,22u)) {
        precise float v10023 = source_exp*coverage;precise float v10024 = 1.0-v10023;precise float v10025 = qcm_fc_lc_sat(v10024);precise float v10026 = 1.0-v10025;
        precise float v10027 = split.f0.g*qcm_fc_lc_c(0x40968520u);precise float v10028 = v10027+qcm_fc_lc_c(0x3edb1bbdu);precise float v10029 = v10026*v10028;
        precise float v10030 = dot(split.mfp,float3(qcm_fc_lc_c(0x3e59b3d0u), qcm_fc_lc_c(0x3f371759u), qcm_fc_lc_c(0x3d93dd98u)));
        precise float v10031 = v10029+v10030;precise float v10032 = qcm_fc_lc_sat(v10031);precise float v10033 = max(v10032,qcm_fc_lc_c(0x3cf5c28fu));
        precise float v10034 = v10033*v10033;precise float v10035 = v10034*v10034;precise float v10036 = v10035*qcm_fc_lc_c(0xc0549a80u);precise float v10037 = exp2(v10036);v10040=1.0-v10037;
    }
    precise float3 v10057_59 = ((float3)(0.0));precise float3 v10060_62 = ((float3)(0.0));
    if (qcm_fc_bit(prefix_y,22u)) {
        precise float3 v10042_46 = v9992_94*prior.reciprocal;v10060_62=v10042_46*coverage;
    } else {
        precise float v10049 = v10040*coverage;precise float3 v10050_54 = v9992_94*prior.reciprocal;v10057_59=v10050_54*v10049;
    }
    r.diffuse=v10057_59+v10013_15;r.specular=v10060_62+v10017_21;
    r.extra_emission=v9846_48;r.transmission=v9992_94;r.medium_weight=v10040;
    if (!qcm_fc_finite(v9762)||!qcm_fc_finite(v9780)||!qcm_fc_finite(v9827)||!qcm_fc_finite(v9871)||!qcm_fc_finite(v9934)
        ||!qcm_fc_finite3(r.diffuse)||!qcm_fc_finite3(r.specular)||!qcm_fc_finite3(r.transmission)||!qcm_fc_finite(r.medium_weight)) {r.issues=qcm_fc_NONFINITE;return r;}
    r.computed=1u;return r;
}