#ifndef RACER_LIGHTING_COLOR_H
#define RACER_LIGHTING_COLOR_H
static const float sky_srgb5[32]={
    0.0000000000e+00f, 2.4282158684e-03f, 5.1815167023e-03f, 9.1340587022e-03f,
    1.5208514423e-02f, 2.2173884793e-02f, 3.0713443733e-02f, 4.0915196907e-02f,
    5.4480276442e-02f, 6.8478169844e-02f, 8.4376211544e-02f, 1.0224173309e-01f,
    1.2477181756e-01f, 1.4702726650e-01f, 1.7144110073e-01f, 1.9806931956e-01f,
    2.3074004852e-01f, 2.6225065753e-01f, 2.9613827080e-01f, 3.3245153635e-01f,
    3.7626212299e-01f, 4.1788507085e-01f, 4.6207699965e-01f, 5.0888132085e-01f,
    5.6471150570e-01f, 6.1720656242e-01f, 6.7244315696e-01f, 7.3046074009e-01f,
    7.9910273801e-01f, 8.6315721345e-01f, 9.3011085838e-01f, 1.0000000000e+00f
};
static const float sky_srgb5_thresholds[31]={
    1.2141079342e-03f, 3.6765073240e-03f, 6.9954101873e-03f, 1.1946592149e-02f,
    1.8500220128e-02f, 2.6241221895e-02f, 3.5601314875e-02f, 4.7414964016e-02f,
    6.1246054232e-02f, 7.6185381481e-02f, 9.3058962847e-02f, 1.1317986476e-01f,
    1.3563332966e-01f, 1.5896083506e-01f, 1.8447499450e-01f, 2.1404114048e-01f,
    2.4620132671e-01f, 2.7889426348e-01f, 3.1398871338e-01f, 3.5396149104e-01f,
    3.9675523073e-01f, 4.3965717384e-01f, 4.8514994006e-01f, 5.3637271563e-01f,
    5.9061884092e-01f, 6.4447968197e-01f, 7.0110189193e-01f, 7.6433227701e-01f,
    8.3076987677e-01f, 8.9626935337e-01f, 9.6468624789e-01f
};
static inline unsigned int racer_lighting_sky_color(unsigned int native_color,const float sky_scale[3]) {
    unsigned int result=native_color&1u;
    for(unsigned int component=0;component<3;++component) {
        unsigned int shift=11-component*5,index=(native_color>>shift)&31u;
        float radiance=sky_srgb5[index]*sky_scale[component];
        unsigned int low=0,high=31;
        while(low<high) {
            unsigned int middle=(low+high)/2;
            if(radiance>=sky_srgb5_thresholds[middle]) low=middle+1;
            else high=middle;
        }
        result|=low<<shift;
    }
    return result|(result<<16);
}
#endif
