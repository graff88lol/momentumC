#pragma once

#include "ship.h"

typedef struct {
    BlueprintBlock blocks[MAX_BLOCKS];
    int count;
    BlockType selected_tool;
    float brush_angle;
} ShipEditor;

void editor_init(ShipEditor* ed, int thrusters, int cannons);
void editor_update(ShipEditor* ed, Vector2 grid_center_px, float cell_size_px);
Vector2 editor_compute_com(const ShipEditor* ed);

