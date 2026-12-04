#pragma once

#include "protocol.h"
#include "raylib.h"

typedef struct {
    int active_hangar_id;
    HangarStock hangar_stock; // Склад текущего ангара, из которого идет стройка
    NetBlueprintBlock blocks[MAX_BLOCKS];
    int count;
    BlockType selected_tool;
    float brush_angle;
} ShipEditor;

void editor_init(ShipEditor* ed);
void editor_enter_hangar(ShipEditor* ed, int hangar_id, HangarStock stock, const NetShipState* ship);
void editor_update(ShipEditor* ed, Vector2 grid_center_px, float cell_size_px);
Vector2 editor_compute_com(const ShipEditor* ed);
