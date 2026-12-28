#pragma once

typedef struct {
    unsigned int owner, target;
    int mode;
    float sequence_time;
} RacerCameraIdentity;

typedef struct {
    float position[3], velocity[3], rotation[9], fov;
    unsigned int frame, mirror;
    int cut;
    RacerCameraIdentity identity;
} RacerCameraHistory;

static inline int racer_update_camera_history(RacerCameraHistory *history,
        RacerCameraIdentity identity, const float camera[16], float fov,
        float far_plane, unsigned int frame, unsigned int mirror) {
    if (history->frame == frame) return history->cut;
    float error = 0, trace = 0;
    for (int i=0; i<3; ++i) {
        float delta=camera[12+i]-history->position[i];
        float prediction=delta-history->velocity[i];
        error+=prediction*prediction;
        history->velocity[i]=delta;
        history->position[i]=camera[12+i];
        for (int j=0; j<3; ++j) {
            float value=camera[i*4+j];
            trace+=value*history->rotation[i*3+j];
            history->rotation[i*3+j]=value;
        }
    }
    int follow=identity.owner && (identity.mode==1 || identity.mode==2 ||
        identity.mode==4 || identity.mode==5);
    int sequence_restart=identity.owner && identity.mode>=7 && identity.mode<=9 &&
        identity.sequence_time<history->identity.sequence_time;
    float limit=far_plane*.1f;
    if (limit<50) limit=50;
    float fov_delta=fov-history->fov;
    int cut=!history->frame || history->frame+1!=frame ||
        identity.owner!=history->identity.owner || identity.target!=history->identity.target ||
        identity.mode!=history->identity.mode || sequence_restart ||
        (!follow && (error>limit*limit || trace<1)) ||
        fov_delta>20 || fov_delta<-20 || mirror!=history->mirror;
    history->identity=identity;
    history->frame=frame;
    history->fov=fov;
    history->mirror=mirror;
    history->cut=cut;
    if (cut) for (int i=0; i<3; ++i) history->velocity[i]=0;
    return cut;
}
