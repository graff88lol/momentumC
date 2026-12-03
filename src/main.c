#include "raylib.h"
#include "box2d/box2d.h"
#include <math.h>

#define PPM 32.0f // Пикселей на 1 метр Box2D
#define MAX_BLOCKS 16

typedef struct {
    b2Vec2 grid_pos;    // Координаты блока в сетке корабля (метры)
    b2Vec2 thrust_dir;  // Куда толкает двигатель (локальный вектор, {0,0} если не двигатель)
    float max_force;    // Максимальная тяга (Ньютоны)
    float throttle;     // Текущая тяга [0..1]
    b2ShapeId shape_id; // Хитбокс блока в Box2D
    bool active;
    Color color;
} ShipBlock;

typedef struct {
    b2BodyId body_id;
    ShipBlock blocks[MAX_BLOCKS];
    int block_count;
} Ship;

// Добавление блока к телу корабля
void add_ship_block(Ship* ship, float gx, float gy, b2Vec2 thrust_dir, float force, Color color) {
    if (ship->block_count >= MAX_BLOCKS) return;

    ShipBlock* b = &ship->blocks[ship->block_count++];
    b->grid_pos = (b2Vec2){gx, gy};
    b->thrust_dir = thrust_dir;
    b->max_force = force;
    b->throttle = 0.0f;
    b->active = true;
    b->color = color;

    // Создаем квадратный хитбокс 1x1 метр со смещением (gx, gy) относительно начала координат тела
    b2Polygon box = b2MakeOffsetBox(0.5f, 0.5f, b->grid_pos, b2MakeRot(0.0f));
    b2ShapeDef shape_def = b2DefaultShapeDef();
    shape_def.density = 1.0f; // Масса блока = 1 * 1 * 1.0 = 1 кг
    
    // Последний параметр false: пересчитаем массу один раз после добавления всех блоков
    b->shape_id = b2CreatePolygonShape(ship->body_id, &shape_def, &box);
}

// Удаление блока (например, при попадании снаряда)
void remove_ship_block(Ship* ship, int index) {
    if (index < 0 || index >= ship->block_count || !ship->blocks[index].active) return;
    
    ship->blocks[index].active = false;
    b2DestroyShape(ship->blocks[index].shape_id, true); // true автоматически пересчитает массу и ЦТ тела!
}

// Абстрактная команда для корабля (не зависит от клавиш)
typedef struct {
    b2Vec2 move;   // Желаемое движение в локальных осях: x [-1..1], y [-1..1]
    float torque;  // Желаемое вращение: [-1..1] (+ по часовой при Y вниз)
} ShipCommand;

// 1. Слой ввода (превращает клавиши в абстрактную команду)
// Позже эту же структуру сможет заполнять ИИ или автопилот
ShipCommand get_player_command(void) {
    ShipCommand cmd = {0};

    // Пока принимаем одну команду за раз, как ты и хотел
    if (IsKeyDown(KEY_W))      cmd.move.y = -1.0f;
    else if (IsKeyDown(KEY_S)) cmd.move.y =  1.0f;
    else if (IsKeyDown(KEY_A)) cmd.move.x = -1.0f;
    else if (IsKeyDown(KEY_D)) cmd.move.x =  1.0f;
    else if (IsKeyDown(KEY_Q)) cmd.torque = -1.0f;
    else if (IsKeyDown(KEY_E)) cmd.torque =  1.0f;

    return cmd;
}

// Теперь cmd.move задается в МИРОВЫХ координатах экрана:
// cmd.move.y = -1.0f -> строго вверх экрана (против гравитации)
// cmd.move.x = +1.0f -> строго вправо экрана
void ship_execute_command(Ship* ship, ShipCommand cmd) {
    const float EPS = 0.01f;
    b2Vec2 com = b2Body_GetLocalCenter(ship->body_id);

    for (int i = 0; i < ship->block_count; i++) {
        ShipBlock* b = &ship->blocks[i];
        b->throttle = 0.0f;
        if (!b->active || b->max_force <= 0.0f) continue;

        // 1. Переводим направление тяги двигателя в МИРОВЫЕ координаты с учетом текущего угла корабля
        b2Vec2 world_thrust_dir = b2Body_GetWorldVector(ship->body_id, b->thrust_dir);

        // 2. Проекция мировой тяги на мировой вектор желаемого движения
        float linear_alignment = world_thrust_dir.x * cmd.move.x + world_thrust_dir.y * cmd.move.y;

        // 3. Крутящий момент считаем в локальных координатах (он инвариантен к повороту)
        float rx = b->grid_pos.x - com.x;
        float ry = b->grid_pos.y - com.y;
        float engine_torque = rx * b->thrust_dir.y - ry * b->thrust_dir.x;
        float angular_alignment = engine_torque * cmd.torque;

        float total_score = linear_alignment + angular_alignment;

        if (total_score > EPS) {
            b->throttle = 1.0f;
        }
    }
}


// Применение сил каждого работающего двигателя в Box2D
void apply_ship_thrust(Ship* ship) {
    for (int i = 0; i < ship->block_count; i++) {
        ShipBlock* b = &ship->blocks[i];
        if (!b->active || b->throttle <= 0.0f) continue;

        // Переводим локальный вектор тяги и точку приложения в мировые координаты
        b2Vec2 local_force = {
            b->thrust_dir.x * b->max_force * b->throttle,
            b->thrust_dir.y * b->max_force * b->throttle
        };
        b2Vec2 world_force = b2Body_GetWorldVector(ship->body_id, local_force);
        b2Vec2 world_point = b2Body_GetWorldPoint(ship->body_id, b->grid_pos);

        // Box2D сам создаст и линейное ускорение, и крутящий момент!
        b2Body_ApplyForce(ship->body_id, world_force, world_point, true);
    }
}

int main(void) {
    InitWindow(1280, 720, "HighFleet Prototype - Raylib + Box2D v3");
    SetTargetFPS(60);

    // 1. Создаем мир Box2D с гравитацией вниз (+Y)
    b2WorldDef world_def = b2DefaultWorldDef();
    world_def.gravity = (b2Vec2){0.0f, 9.8f};
    b2WorldId world_id = b2CreateWorld(&world_def);

    // 2. Создаем землю
    b2BodyDef ground_def = b2DefaultBodyDef();
    ground_def.position = (b2Vec2){20.0f, 20.0f};
    b2BodyId ground_id = b2CreateBody(world_id, &ground_def);
    b2Polygon ground_box = b2MakeBox(20.0f, 1.0f);
    b2ShapeDef ground_shape = b2DefaultShapeDef();
    b2CreatePolygonShape(ground_id, &ground_shape, &ground_box);

    // 3. Собираем корабль
    Ship ship = {0};
    b2BodyDef ship_def = b2DefaultBodyDef();
    ship_def.type = b2_dynamicBody;
    ship_def.position = (b2Vec2){20.0f, 10.0f};
    ship_def.angularDamping = 0.5f; // Немного гасим вращение для удобства теста
    ship.body_id = b2CreateBody(world_id, &ship_def);

    // Центральный корпус
    add_ship_block(&ship,  0.0f, 0.0f, (b2Vec2){0.0f, 0.0f}, 0.0f, GRAY);
    // Главный нижний маршевый двигатель (толкает вверх: 0, -1)
    add_ship_block(&ship,  0.0f, 1.0f, (b2Vec2){0.0f, -1.0f}, 45.0f, ORANGE);
    // Левый маневровый (толкает вправо: 1, 0)
    add_ship_block(&ship, -1.0f, 0.0f, (b2Vec2){1.0f, 0.0f}, 20.0f, SKYBLUE);
    // Правый маневровый (толкает влево: -1, 0)
    add_ship_block(&ship,  1.0f, 0.0f, (b2Vec2){-1.0f, 0.0f}, 20.0f, SKYBLUE);

    // Было: b2Vec2 world_com = b2Body_GetWorldCenterOfMass(ship.body_id);
    b2Vec2 world_com = b2Body_GetWorldCenter(ship.body_id);

    while (!WindowShouldClose()) {
        // Тест отстрела правого двигателя по клавише X
        if (IsKeyPressed(KEY_X)) {
            remove_ship_block(&ship, 3);
        }

        ShipCommand cmd = get_player_command();
        ship_execute_command(&ship, cmd);

        apply_ship_thrust(&ship);

        // Шаг физики (60 Гц, 4 подшага солвера)
        b2World_Step(world_id, 1.0f / 60.0f, 4);

        // --- Отрисовка ---
        BeginDrawing();
        ClearBackground((Color){20, 24, 30, 255});

        // Рисуем землю
        DrawRectangle(0, (int)((20.0f - 1.0f) * PPM), 1280, (int)(2.0f * PPM), DARKGREEN);

        // Получаем угол корабля в градусах для Raylib
        b2Rot rot = b2Body_GetRotation(ship.body_id);
        float angle_deg = b2Rot_GetAngle(rot) * RAD2DEG;

        // Рисуем каждый блок корабля
        for (int i = 0; i < ship.block_count; i++) {
            ShipBlock* b = &ship.blocks[i];
            if (!b->active) continue;

            b2Vec2 world_pos = b2Body_GetWorldPoint(ship.body_id, b->grid_pos);
            Rectangle rect = { world_pos.x * PPM, world_pos.y * PPM, PPM, PPM };
            Vector2 origin = { PPM * 0.5f, PPM * 0.5f };

            DrawRectanglePro(rect, origin, angle_deg, b->color);
            DrawRectangleLinesEx((Rectangle){rect.x - origin.x, rect.y - origin.y, PPM, PPM}, 1, BLACK);

            // Если двигатель работает — рисуем индикатор тяги
            if (b->throttle > 0.0f) {
                DrawCircle((int)(world_pos.x * PPM), (int)(world_pos.y * PPM), 6.0f, YELLOW);
            }
        }

        // Было: b2Vec2 world_com = b2Body_GetWorldCenterOfMass(ship.body_id);
        b2Vec2 world_com = b2Body_GetWorldCenter(ship.body_id);
        DrawCircle((int)(world_com.x * PPM), (int)(world_com.y * PPM), 4.0f, RED);

        DrawText("WASD / QE - Thrust & Rotate | X - Destroy Right Thruster", 20, 20, 20, RAYWHITE);
        EndDrawing();
    }

    b2DestroyWorld(world_id);
    CloseWindow();
    return 0;
}

