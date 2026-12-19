#pragma once
#include <stdbool.h>

void cloud_start(void);
bool cloud_command(int *level);
void cloud_report(int level, bool sync_desired);
