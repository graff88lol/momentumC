#include "ship.h"
#include <math.h>

void ship_build_from_blueprint(b2WorldId world_id, Ship* ship, const BlueprintBlock* bp, int count, b2Vec2 spawn_pos) {
    if (b2Body_IsValid(ship->body_id)) {
        b2DestroyBody(ship->body_id);
    }
    *ship = (Ship){0};

    b2BodyDef ship_def = b2DefaultBodyDef();
    ship_def.type = b2_dynamicBody;
    ship_def.position = spawn_pos;
    ship_def.angularDamping = 0.4f;
    ship_def.linearDamping = 0.1f;
    ship->body_id = b2CreateBody(world_id, &ship_def);

    for (int i = 0; i < count && i < MAX_BLOCKS; i++) {
        if (bp[i].type == BLOCK_NONE) continue;

        ShipBlock* b = &ship->blocks[ship->block_count++];
        b->bp = bp[i];
        b->throttle = 0.0f;
        b->active = true;

        if (bp[i].type == BLOCK_THRUSTER) {
            b->thrust_dir = (b2Vec2){cosf(bp[i].thrust_angle), sinf(bp[i].thrust_angle)};
        } else {
            b->thrust_dir = (b2Vec2){0.0f, 0.0f};
        }

        b2Vec2 local_pos = {(float)bp[i].gx, (float)bp[i].gy};
        b2Polygon box = b2MakeOffsetBox(0.5f, 0.5f, local_pos, b2MakeRot(0.0f));
        b2ShapeDef shape_def = b2DefaultShapeDef();
        shape_def.density = 1.0f;
        b->shape_id = b2CreatePolygonShape(ship->body_id, &shape_def, &box);
    }

    b2Body_UpdateMassFromShapes(ship->body_id);
}

void ship_generate_random_blueprint(BlueprintBlock* out_bp, int* out_count, int total_blocks, int thrusters) {
    int coords[MAX_BLOCKS][2];
    coords[0][0] = 0;
    coords[0][1] = 0;
    int placed = 1;

    const int dirs[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    while (placed < total_blocks && placed < MAX_BLOCKS) {
        int base_idx = GetRandomValue(0, placed - 1);
        int d = GetRandomValue(0, 3);
        int nx = coords[base_idx][0] + dirs[d][0];
        int ny = coords[base_idx][1] + dirs[d][1];

        if (nx < -GRID_RADIUS || nx > GRID_RADIUS || ny < -GRID_RADIUS || ny > GRID_RADIUS) continue;

        bool exists = false;
        for (int i = 0; i < placed; i++) {
            if (coords[i][0] == nx && coords[i][1] == ny) { exists = true; break; }
        }
        if (!exists) {
            coords[placed][0] = nx;
            coords[placed][1] = ny;
            placed++;
        }
    }

    bool is_thruster[MAX_BLOCKS] = {false};
    int assigned = 0;
    while (assigned < thrusters && assigned < placed - 1) {
        int idx = GetRandomValue(1, placed - 1);
        if (!is_thruster[idx]) {
            is_thruster[idx] = true;
            assigned++;
        }
    }

    *out_count = placed;
    for (int i = 0; i < placed; i++) {
        out_bp[i].gx = coords[i][0];
        out_bp[i].gy = coords[i][1];
        if (is_thruster[i]) {
            out_bp[i].type = BLOCK_THRUSTER;
            // Кратно 15 градусам для аккуратности
            out_bp[i].thrust_angle = (float)(GetRandomValue(0, 23) * 15) * DEG2RAD;
            out_bp[i].max_force = 45.0f;
        } else {
            out_bp[i].type = BLOCK_HULL;
            out_bp[i].thrust_angle = 0.0f;
            out_bp[i].max_force = 0.0f;
        }
    }
}

void ship_remove_random_thruster(Ship* ship) {
    for (int i = ship->block_count - 1; i >= 1; i--) {
        if (ship->blocks[i].active && ship->blocks[i].bp.type == BLOCK_THRUSTER) {
            ship->blocks[i].active = false;
            b2DestroyShape(ship->blocks[i].shape_id, true);
            break;
        }
    }
}

void ship_execute_command(Ship* ship, ShipCommand cmd) {
    const float EPS = 0.05f;
    b2Vec2 com = b2Body_GetLocalCenter(ship->body_id);

    for (int i = 0; i < ship->block_count; i++) {
        ShipBlock* b = &ship->blocks[i];
        b->throttle = 0.0f;
        if (!b->active || b->bp.type != BLOCK_THRUSTER) continue;

        b2Vec2 world_thrust_dir = b2Body_GetWorldVector(ship->body_id, b->thrust_dir);
        float linear_alignment = world_thrust_dir.x * cmd.move.x + world_thrust_dir.y * cmd.move.y;

        float rx = (float)b->bp.gx - com.x;
        float ry = (float)b->bp.gy - com.y;
        float engine_torque = rx * b->thrust_dir.y - ry * b->thrust_dir.x;
        float angular_alignment = engine_torque * cmd.torque;

        if (linear_alignment + angular_alignment > EPS) {
            b->throttle = 1.0f;
        }
    }
}

void ship_apply_thrust(Ship* ship) {
    for (int i = 0; i < ship->block_count; i++) {
        ShipBlock* b = &ship->blocks[i];
        if (!b->active || b->throttle <= 0.0f) continue;

        b2Vec2 local_force = {
            b->thrust_dir.x * b->bp.max_force * b->throttle,
            b->thrust_dir.y * b->bp.max_force * b->throttle
        };
        b2Vec2 world_force = b2Body_GetWorldVector(ship->body_id, local_force);
        b2Vec2 world_point = b2Body_GetWorldPoint(ship->body_id, (b2Vec2){(float)b->bp.gx, (float)b->bp.gy});

        b2Body_ApplyForce(ship->body_id, world_force, world_point, true);
    }
}

