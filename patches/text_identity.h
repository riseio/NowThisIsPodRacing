#pragma once

static inline unsigned int racer_text_topic(const char *text,unsigned int limit) {
    unsigned int hash=2166136261u;int number=0;
    if(!text) return 0;
    for(unsigned int i=0;i<limit && text[i];++i) {
        unsigned char c=text[i];
        if(c>='0' && c<='9') {
            if(number) continue;
            c='#';number=1;
        } else number=0;
        hash=(hash^c)*16777619u;
    }
    return hash ? hash : 1;
}
