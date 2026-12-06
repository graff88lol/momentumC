#define _XOPEN_SOURCE_EXTENDED
#include "server_ui.h"
#include <ncurses.h>
#include <locale.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

#include <stdlib.h>

#define UI_LOG_LINES 12
#define UI_LOG_LEN   64

static char g_logs[UI_LOG_LINES][UI_LOG_LEN];
static int g_log_count = 0;

// Палитра цветов пикселей (0..7 стандартные цвета ncurses)
enum {
    PIX_BG      = 0, // Черный (пустота)
    PIX_WALL    = 1, // Синий/темный (неразрушимая стена)
    PIX_HULL    = 2, // Белый/серый (разрушаемый блок)
    PIX_HANGAR  = 3, // Голубой (ангар)
    PIX_RES     = 4, // Желтый (ресурсы)
    PIX_SHIP    = 5  // Красный (центр масс корабля)
};

static short pix_to_curses_color(uint8_t p) {
    switch (p) {
        case PIX_WALL:   return COLOR_BLUE;
        case PIX_HULL:   return COLOR_WHITE;
        case PIX_HANGAR: return COLOR_CYAN;
        case PIX_RES:    return COLOR_YELLOW;
        case PIX_SHIP:   return COLOR_RED;
        default:         return COLOR_BLACK;
    }
}

void server_ui_init(void) {
    setlocale(LC_ALL, "");
    initscr();
    cbreak();
    noecho();
    curs_set(0);
    nodelay(stdscr, TRUE);
    keypad(stdscr, TRUE);

    if (has_colors()) {
        start_color();
        // Регистрируем все 36 комбинаций (6 цветов FG x 6 цветов BG) в парах 1..36
        for (uint8_t fg = 0; fg < 6; fg++) {
            for (uint8_t bg = 0; bg < 6; bg++) {
                short pair_id = (short)(1 + fg * 6 + bg);
                init_pair(pair_id, pix_to_curses_color(fg), pix_to_curses_color(bg));
            }
        }
        // Служебные пары для текста интерфейса
        init_pair(40, COLOR_GREEN, COLOR_BLACK);
        init_pair(41, COLOR_CYAN,  COLOR_BLACK);
        init_pair(42, COLOR_RED,   COLOR_BLACK);
        init_pair(43, COLOR_YELLOW, COLOR_BLACK);
    }
}

void server_ui_shutdown(void) {
    endwin();
}

void server_ui_log(const char* fmt, ...) {
    if (g_log_count < UI_LOG_LINES) {
        va_list args;
        va_start(args, fmt);
        vsnprintf(g_logs[g_log_count++], UI_LOG_LEN, fmt, args);
        va_end(args);
    } else {
        memmove(g_logs[0], g_logs[1], sizeof(g_logs[0]) * (UI_LOG_LINES - 1));
        va_list args;
        va_start(args, fmt);
        vsnprintf(g_logs[UI_LOG_LINES - 1], UI_LOG_LEN, fmt, args);
        va_end(args);
    }
}

static void draw_box_frame(int y, int x, int h, int w, const char* title) {
    mvaddch(y, x, ACS_ULCORNER);
    mvaddch(y, x + w - 1, ACS_URCORNER);
    mvaddch(y + h - 1, x, ACS_LLCORNER);
    mvaddch(y + h - 1, x + w - 1, ACS_LRCORNER);
    for (int i = 1; i < w - 1; i++) {
        mvaddch(y, x + i, ACS_HLINE);
        mvaddch(y + h - 1, x + i, ACS_HLINE);
    }
    for (int j = 1; j < h - 1; j++) {
        mvaddch(y + j, x, ACS_VLINE);
        mvaddch(y + j, x + w - 1, ACS_VLINE);
    }
    if (title) {
        attron(COLOR_PAIR(41) | A_BOLD);
        mvprintw(y, x + 2, " %s ", title);
        attroff(COLOR_PAIR(41) | A_BOLD);
    }
}

bool server_ui_update_and_draw(const SimWorld* sim, uint16_t port, uint32_t sim_tick,
                               float next_income_sec, const double* last_seen_ago,
                               bool* out_regen_world) {
    if (out_regen_world) *out_regen_world = false;

    int ch = getch();
    if (ch == 'q' || ch == 'Q' || ch == 27) {
        return false;
    }
    if ((ch == 'r' || ch == 'R') && out_regen_world) {
        *out_regen_world = true;
    }

    // 1. Формируем пиксельный буфер 64x64
    uint8_t pix[WORLD_GRID_H][WORLD_GRID_W] = {0};

    for (int y = 0; y < WORLD_GRID_H; y++) {
        for (int x = 0; x < WORLD_GRID_W; x++) {
            uint8_t t = sim->world[y][x].type;
            if (t == WORLD_TILE_INDESTRUCTIBLE) pix[y][x] = PIX_WALL;
            else if (t == WORLD_TILE_HULL)      pix[y][x] = PIX_HULL;
        }
    }

    // Ангары (крестик 3x3 из голубых пикселей)
    for (int h = 0; h < HANGAR_COUNT; h++) {
        int hx = (int)roundf(sim->hangars[h].pos.x);
        int hy = (int)roundf(sim->hangars[h].pos.y);
        for (int dy = -1; dy <= 1; dy++) {
            for (int dx = -1; dx <= 1; dx++) {
                if (abs(dx) + abs(dy) <= 1 &&
                    hx + dx >= 0 && hx + dx < WORLD_GRID_W &&
                    hy + dy >= 0 && hy + dy < WORLD_GRID_H) {
                    pix[hy + dy][hx + dx] = PIX_HANGAR;
                }
            }
        }
    }

    // Ресурсы в мире (желтые пиксели)
    for (int r = 0; r < MAX_WORLD_RESOURCES; r++) {
        if (!sim->resources[r].active || !b2Body_IsValid(sim->resources[r].body_id)) continue;
        b2Vec2 rpos = b2Body_GetPosition(sim->resources[r].body_id);
        int rx = (int)rpos.x;
        int ry = (int)rpos.y;
        if (rx >= 0 && rx < WORLD_GRID_W && ry >= 0 && ry < WORLD_GRID_H) {
            pix[ry][rx] = PIX_RES;
        }
    }

    // Корабли игроков (красный пиксель в центре масс поверх всего)
    for (int p = 0; p < MAX_PLAYERS; p++) {
        const SimPlayer* sp = &sim->players[p];
        if (!sp->connected || sp->in_hangar || !b2Body_IsValid(sp->body_id)) continue;
        b2Vec2 com = b2Body_GetWorldCenter(sp->body_id);
        int sx = (int)com.x;
        int sy = (int)com.y;
        if (sx >= 0 && sx < WORLD_GRID_W && sy >= 0 && sy < WORLD_GRID_H) {
            pix[sy][sx] = PIX_SHIP;
        }
    }

    erase();

    // 2. Левое окно: карта 64x32 символов (полупиксели)
    int map_x = 1, map_y = 1;
    draw_box_frame(map_y, map_x, (WORLD_GRID_H / 2) + 2, WORLD_GRID_W + 2, "MOMENTUM-C WORLD (64x64)");

    for (int row = 0; row < WORLD_GRID_H / 2; row++) {
        int y_top = row * 2;
        int y_bot = row * 2 + 1;
        move(map_y + 1 + row, map_x + 1);

        for (int x = 0; x < WORLD_GRID_W; x++) {
            uint8_t bg = pix[y_top][x];
            uint8_t fg = pix[y_bot][x];
            short pair_id = (short)(1 + fg * 6 + bg);
            attron(COLOR_PAIR(pair_id));
            addstr("\u2584"); // Нижняя половина квадрата (FG = низ, BG = верх)
            attroff(COLOR_PAIR(pair_id));
        }
    }

    // Легенда под картой
    int leg_y = map_y + (WORLD_GRID_H / 2) + 2;
    attron(COLOR_PAIR(42) | A_BOLD); mvprintw(leg_y, 2, "\u2588 Ship"); attroff(COLOR_PAIR(42) | A_BOLD);
    attron(COLOR_PAIR(41));          mvprintw(leg_y, 12, "\u2588 Hangar"); attroff(COLOR_PAIR(41));
    attron(COLOR_PAIR(43));          mvprintw(leg_y, 23, "\u2588 Res"); attroff(COLOR_PAIR(43));
    mvprintw(leg_y, 32, "\u2588 Hull  [R] Regen Map  [Q] Quit");

    // 3. Правая панель: статус сервера, игроки и лог событий
    int panel_x = map_x + WORLD_GRID_W + 4;
    int panel_w = 54;

    draw_box_frame(1, panel_x, 7, panel_w, "SERVER STATUS");
    attron(COLOR_PAIR(40) | A_BOLD);
    mvprintw(2, panel_x + 2, "ONLINE");
    attroff(COLOR_PAIR(40) | A_BOLD);
    mvprintw(2, panel_x + 10, "| UDP :%u | WS :8080", port);
    mvprintw(3, panel_x + 2, "World Seed : %u", sim->world_seed);
    mvprintw(4, panel_x + 2, "Sim Tick   : %u (Scale: %.2fx)", sim_tick, SIM_TIME_SCALE);
    mvprintw(5, panel_x + 2, "Next +1 Res: %.1f sec", next_income_sec);

    draw_box_frame(9, panel_x, 4 + MAX_PLAYERS * 2, panel_w, "CONNECTED PLAYERS");
    for (int i = 0; i < MAX_PLAYERS; i++) {
        int py = 10 + i * 2;
        const SimPlayer* sp = &sim->players[i];
        if (!sp->connected) {
            mvprintw(py, panel_x + 2, "Player #%d: [ Empty Slot ]", i + 1);
            continue;
        }
        int alive = 0;
        for (int b = 0; b < sp->block_count; b++) if (sp->blocks[b].active) alive++;

        if (sp->in_hangar) {
            attron(COLOR_PAIR(41));
            mvprintw(py, panel_x + 2, "Player #%d: DOCKED IN HANGAR #%d", i + 1, sp->current_hangar_id + 1);
            attroff(COLOR_PAIR(41));
        } else if (b2Body_IsValid(sp->body_id)) {
            b2Vec2 com = b2Body_GetWorldCenter(sp->body_id);
            attron(COLOR_PAIR(40));
            mvprintw(py, panel_x + 2, "Player #%d: FLYING (%.1f, %.1f)", i + 1, com.x, com.y);
            attroff(COLOR_PAIR(40));
        }
        mvprintw(py + 1, panel_x + 4, "Blocks: %d/%d | Rev: %u | Idle: %.1fs",
                 alive, sp->block_count, sp->ship_revision, last_seen_ago[i]);
    }

    int log_y = 14 + MAX_PLAYERS * 2;
    draw_box_frame(log_y, panel_x, UI_LOG_LINES + 2, panel_w, "EVENT LOG");
    for (int i = 0; i < g_log_count; i++) {
        mvprintw(log_y + 1 + i, panel_x + 2, "%-*.*s", panel_w - 4, panel_w - 4, g_logs[i]);
    }

    refresh();
    return true;
}

