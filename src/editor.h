#pragma once

#include "protocol.h"
#include "raylib.h"

typedef struct {
    NetBlueprintBlock blocks[MAX_BLOCKS];
    int count;
    BlockType selected_tool;
    float brush_angle;
} ShipEditor;

void editor_init(ShipEditor* ed);
void editor_sync_from_net_ship(ShipEditor* ed, const NetShipState* ship);
void editor_update(ShipEditor* ed, Vector2 grid_center_px, float cell_size_px);
Vector2 editor_compute_com(const ShipEditor* ed);
void editor_count_stored_resources(const ShipEditor* ed, int* out_steel, int* out_mech, int* out_fuel);

