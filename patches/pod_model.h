#pragma once
struct RacerPodModel;
int racer_create_pod_model(const struct RacerPodModel *model,unsigned int numbers[4]);
int racer_rom_model(int number);
void racer_shape_pod_model(int number,unsigned int *parts);
int racer_pod_model_memory(unsigned int address,unsigned int size);
