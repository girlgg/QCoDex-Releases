struct qcm_MfpDonorOutput {
    float3 diffuse : SV_Target1;
    uint coverage : SV_Coverage;
};

uint qcm_mfp_status_word(uint2 pixel, uint sample_index) {
    return (pixel.y * engine_preparation_extent.viewport.x + pixel.x) * 4u + sample_index;
}

uint qcm_mfp_status_or(uint word, uint value) {
    uint previous;
    InterlockedOr(engine_preparation_mfp_status[word], value, previous);
    return previous;
}

/** @brief 发布调用方已计算的 D0，并保留原 finite、重复写入和样本覆盖状态。 */
qcm_MfpDonorOutput qcm_mfp_publish_diffuse(float3 diffuse, uint2 pixel, uint sample_index) {
    uint word = qcm_mfp_status_word(pixel,sample_index);
    qcm_MfpDonorOutput output = (qcm_MfpDonorOutput)0;
    output.coverage = 1u << sample_index;
    if (!all(isfinite(diffuse))) {
        qcm_mfp_status_or(word,4u);
        return output;
    }
    uint previous = qcm_mfp_status_or(word,2u);
    if ((previous & 2u) != 0u) {
        qcm_mfp_status_or(word,8u);
        return output;
    }
    output.diffuse = diffuse;
    return output;
}
