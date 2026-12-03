#ifndef RENDER_H
#define RENDER_H

#include "ship.h"
#include "editor.h"

void render_flight_scene(const Ship* ship);
void render_editor_scene(const ShipEditor* ed, Vector2 grid_center_px, float cell_size_px);

#endif

