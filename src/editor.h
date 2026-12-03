#ifndef EDITOR_H
#define EDITOR_H

#include "ship.h"

typedef struct {
    BlueprintBlock blocks[MAX_BLOCKS];
    int count;
    BlockType selected_tool;
    float brush_angle;
} ShipEditor;

void editor_init(ShipEditor* ed);
void editor_update(ShipEditor* ed, Vector2 grid_center_px, float cell_size_px);
Vector2 editor_compute_com(const ShipEditor* ed);

#endif
