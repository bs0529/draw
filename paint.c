#include <SDL.h>
#include <SDL_image.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>

#define W 512
#define H 512
#define S 2
#define UI_H 40 
typedef struct { int p[H][W]; } Canvas;
typedef struct { Canvas d[50]; int t, s; } Stack;

Canvas cv;
Stack un = { .t = -1, .s = 0 }, re = { .t = -1, .s = 0 };

int col = 1;      
int br = 1;       
int tool = 0;     
int fill_on = 0;  

/* ================= 기본 기능 ================= */
void clear(Canvas* c) {
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) c->p[y][x] = 0;
}

void push(Stack* s, Canvas* c) {
    s->t = (s->t + 1) % 50;
    s->d[s->t] = *c;
    if (s->s < 50) s->s++;
}

int pop(Stack* s, Canvas* c) {
    if (!s->s) return 0;
    *c = s->d[s->t];
    s->t = (s->t - 1 + 50) % 50;
    s->s--;
    return 1;
}

void undo() { Canvas t; if (pop(&un, &t)) { push(&re, &cv); cv = t; } }
void redo() { Canvas t; if (pop(&re, &t)) { push(&un, &cv); cv = t; } }

/* ================= 저장 기능 ================= */
void save_png(const char* filename) {
    SDL_Surface* surf = SDL_CreateRGBSurface(0, W, H, 32, 0x00FF0000, 0x0000FF00, 0x000000FF, 0xFF000000);
    if (!surf) return;

    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            Uint32 pixel_col;
            int v = cv.p[y][x];
            if (v == 1)      pixel_col = SDL_MapRGB(surf->format, 0, 0, 0);
            else if (v == 2) pixel_col = SDL_MapRGB(surf->format, 255, 0, 0);
            else if (v == 3) pixel_col = SDL_MapRGB(surf->format, 0, 255, 0);
            else if (v == 4) pixel_col = SDL_MapRGB(surf->format, 0, 0, 255);
            else if (v == 5) pixel_col = SDL_MapRGB(surf->format, 255, 255, 0);
            else             pixel_col = SDL_MapRGB(surf->format, 255, 255, 255);
            ((Uint32*)surf->pixels)[y * W + x] = pixel_col;
        }
    }
    IMG_SavePNG(surf, filename);
    SDL_FreeSurface(surf);
}

/* ================= 그리기 도구 ================= */
void dot(Canvas* c, int x, int y, int v) {
    for (int dy = -br; dy <= br; dy++) {
        for (int dx = -br; dx <= br; dx++) {
            if (dx * dx + dy * dy <= br * br) {
                int nx = x + dx, ny = y + dy;
                if (nx >= 0 && nx < W && ny >= 0 && ny < H) c->p[ny][nx] = v;
            }
        }
    }
}

void line(Canvas* c, int x1, int y1, int x2, int y2, int v) {
    int dx = abs(x2 - x1), dy = abs(y2 - y1);
    int sx = x1 < x2 ? 1 : -1, sy = y1 < y2 ? 1 : -1;
    int err = dx - dy;
    while (1) {
        dot(c, x1, y1, v);
        if (x1 == x2 && y1 == y2) break;
        int e2 = err * 2;
        if (e2 > -dy) { err -= dy; x1 += sx; }
        if (e2 < dx) { err += dx; y1 += sy; }
    }
}

void preview_dot(SDL_Renderer* r, int x, int y) {
    for (int dy = -br; dy <= br; dy++) {
        for (int dx = -br; dx <= br; dx++) {
            if (dx * dx + dy * dy <= br * br) {
                SDL_Rect pixel = { (x + dx) * S, (y + dy) * S + UI_H, S, S };
                SDL_RenderFillRect(r, &pixel);
            }
        }
    }
}

void preview_line(SDL_Renderer* r, int x1, int y1, int x2, int y2) {
    int dx = abs(x2 - x1), dy = abs(y2 - y1);
    int sx = x1 < x2 ? 1 : -1, sy = y1 < y2 ? 1 : -1;
    int err = dx - dy;
    while (1) {
        preview_dot(r, x1, y1);
        if (x1 == x2 && y1 == y2) break;
        int e2 = err * 2;
        if (e2 > -dy) { err -= dy; x1 += sx; }
        if (e2 < dx) { err += dx; y1 += sy; }
    }
}

void rect(Canvas* c, int x1, int y1, int x2, int y2, int v) {
    line(c, x1, y1, x2, y1, v); line(c, x2, y1, x2, y2, v);
    line(c, x2, y2, x1, y2, v); line(c, x1, y2, x1, y1, v);
}

void ellipse(Canvas* c, int cx, int cy, int rx, int ry, int v) {
    if (rx <= 0 || ry <= 0) return;
    int max_r = (rx > ry) ? rx : ry;
    double step = 1.0 / max_r;
    int lx = cx + rx, ly = cy;
    for (double i = step; i <= 6.28 + step; i += step) {
        int nx = cx + (int)(rx * cos(i));
        int ny = cy + (int)(ry * sin(i));
        line(c, lx, ly, nx, ny, v);
        lx = nx; ly = ny;
    }
}

void fill(Canvas* c, int sx, int sy, int nv) {
    int ov = c->p[sy][sx]; if (ov == nv) return;
    int* qx = malloc(W * H * sizeof(int)), * qy = malloc(W * H * sizeof(int));
    int f = 0, b = 0;
    qx[b] = sx; qy[b] = sy; b++; c->p[sy][sx] = nv;
    while (f < b) {
        int x = qx[f], y = qy[f++];
        int dx[4] = { 1,-1,0,0 }, dy[4] = { 0,0,1,-1 };
        for (int i = 0; i < 4; i++) {
            int nx = x + dx[i], ny = y + dy[i];
            if (nx >= 0 && nx < W && ny >= 0 && ny < H && c->p[ny][nx] == ov) {
                c->p[ny][nx] = nv; qx[b] = nx; qy[b] = ny; b++;
            }
        }
    }
    free(qx); free(qy);
}

void set_render_color(SDL_Renderer* r, int v) {
    if (v == 1) SDL_SetRenderDrawColor(r, 0, 0, 0, 255);
    else if (v == 2) SDL_SetRenderDrawColor(r, 255, 0, 0, 255);
    else if (v == 3) SDL_SetRenderDrawColor(r, 0, 255, 0, 255);
    else if (v == 4) SDL_SetRenderDrawColor(r, 0, 0, 255, 255);
    else if (v == 5) SDL_SetRenderDrawColor(r, 255, 255, 0, 255);
    else SDL_SetRenderDrawColor(r, 255, 255, 255, 255); 
}

/* ================= 메인 함수 ================= */
int main(int argc, char* argv[]) {
    SDL_Init(SDL_INIT_VIDEO);
    IMG_Init(IMG_INIT_PNG);
    SDL_Window* w = SDL_CreateWindow("Pixel Paint", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, W * S, H * S + UI_H, 0);
    SDL_Renderer* r = SDL_CreateRenderer(w, -1, SDL_RENDERER_ACCELERATED);

    clear(&cv);
    int run = 1, draw = 0, erase = 0, lx = 0, ly = 0, mx = 0, my = 0;

    while (run) {
        SDL_Event e;
        const Uint8* ks = SDL_GetKeyboardState(NULL); // 키 상태 가져오기

        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) run = 0;
            mx = e.motion.x / S; 
            my = (e.motion.y - UI_H) / S;

            if (e.type == SDL_MOUSEBUTTONDOWN) {
                if (my < 0) continue;
                push(&un, &cv); re.s = 0; re.t = -1; 
                if (fill_on) fill(&cv, mx, my, col);
                else {
                    draw = 1; erase = (e.button.button == SDL_BUTTON_RIGHT);
                    lx = mx; ly = my;
                    if (tool == 0) dot(&cv, mx, my, erase ? 0 : col);
                }
            }
            if (e.type == SDL_MOUSEMOTION && draw && !fill_on) {
                if (my < 0) continue;
                if (tool == 0) { line(&cv, lx, ly, mx, my, erase ? 0 : col); lx = mx; ly = my; }
            }
            if (e.type == SDL_MOUSEBUTTONUP && draw) {
                draw = 0;
                if (my < 0) continue;

                int cur_mx = mx, cur_my = my;
                // Shift를 누르고 있으면 정사각형/정원 로직 적용
                if (ks[SDL_SCANCODE_LSHIFT] || ks[SDL_SCANCODE_RSHIFT]) {
                    int dx = cur_mx - lx, dy = cur_my - ly;
                    int size = abs(dx) > abs(dy) ? abs(dx) : abs(dy);
                    cur_mx = lx + (dx >= 0 ? size : -size);
                    cur_my = ly + (dy >= 0 ? size : -size);
                }

                if (tool == 1) rect(&cv, lx, ly, cur_mx, cur_my, erase ? 0 : col);
                if (tool == 2) ellipse(&cv, (lx + cur_mx) / 2, (ly + cur_my) / 2, abs(cur_mx - lx) / 2, abs(cur_my - ly) / 2, erase ? 0 : col);
            }
            if (e.type == SDL_KEYDOWN) {
                SDL_Keycode k = e.key.keysym.sym;
                if (ks[SDL_SCANCODE_LCTRL] && k == SDLK_z) undo();
                if (ks[SDL_SCANCODE_LCTRL] && k == SDLK_y) redo();
                if (k == SDLK_0) { push(&un, &cv); clear(&cv); } 
                if (k >= SDLK_1 && k <= SDLK_5) col = k - SDLK_0;
                if (k == SDLK_p) { tool = 0; fill_on = 0; }
                if (k == SDLK_r) { tool = 1; fill_on = 0; }
                if (k == SDLK_c) { tool = 2; fill_on = 0; }
                if (k == SDLK_f) fill_on = !fill_on;
                if (k == SDLK_s) save_png("art.png");
                if (k == SDLK_LEFT && br > 0) br--;
                if (k == SDLK_RIGHT && br < 5) br++;
            }
        }

        /* --- 렌더링 --- */
        SDL_SetRenderDrawColor(r, 255, 255, 255, 255);
        SDL_RenderClear(r);

        for (int y = 0; y < H; y++) {
            for (int x = 0; x < W; x++) {
                if (cv.p[y][x] == 0) continue;
                set_render_color(r, cv.p[y][x]);
                SDL_RenderFillRect(r, &(SDL_Rect){x * S, y * S + UI_H, S, S});
            }
        }

        // 미리보기 렌더링 시에도 Shift 적용
        if (draw && !fill_on) {
            set_render_color(r, erase ? 0 : col);
            int p_mx = mx, p_my = my;
            if (ks[SDL_SCANCODE_LSHIFT] || ks[SDL_SCANCODE_RSHIFT]) {
                int dx = p_mx - lx, dy = p_my - ly;
                int size = abs(dx) > abs(dy) ? abs(dx) : abs(dy);
                p_mx = lx + (dx >= 0 ? size : -size);
                p_my = ly + (dy >= 0 ? size : -size);
            }

            if (tool == 1) { 
                preview_line(r, lx, ly, p_mx, ly);
                preview_line(r, p_mx, ly, p_mx, p_my);
                preview_line(r, p_mx, p_my, lx, p_my);
                preview_line(r, lx, p_my, lx, ly);
            } else if (tool == 2) { 
                int cx = (lx + p_mx) / 2, cy = (ly + p_my) / 2, rx = abs(p_mx - lx) / 2, ry = abs(p_my - ly) / 2;
                if (rx > 0 && ry > 0) {
                    int plx = cx + rx, ply = cy;
                    double step = 1.0 / (rx > ry ? rx : ry);
                    for (double i = step; i <= 6.28 + step; i += step) {
                        int pnx = cx + (int)(rx * cos(i)), pny = cy + (int)(ry * sin(i));
                        preview_line(r, plx, ply, pnx, pny);
                        plx = pnx; ply = pny;
                    }
                }
            }
        }

        // UI 영역 생략 (기존과 동일)
        SDL_SetRenderDrawColor(r, 80, 80, 80, 255);
        SDL_RenderFillRect(r, &(SDL_Rect){0, 0, W * S, UI_H});
        for (int i = 1; i <= 5; i++) {
            set_render_color(r, i);
            SDL_Rect box = {10 + (i - 1) * 35, 10, 25, 20};
            SDL_RenderFillRect(r, &box);
            if (col == i) { SDL_SetRenderDrawColor(r, 255, 255, 255, 255); SDL_RenderDrawRect(r, &box); }
        }
        SDL_SetRenderDrawColor(r, 200, 200, 200, 255);
        if (fill_on) { SDL_SetRenderDrawColor(r, 0, 200, 255, 255); SDL_RenderFillRect(r, &(SDL_Rect){200, 10, 25, 20}); } 
        else if (tool == 0) SDL_RenderDrawLine(r, 200, 10, 225, 30); 
        else if (tool == 1) SDL_RenderDrawRect(r, &(SDL_Rect){200, 10, 25, 20}); 
        else if (tool == 2) {
            for (double i = 0; i < 6.28; i += 0.1) 
                SDL_RenderDrawPoint(r, 212 + (int)(9 * cos(i)), 20 + (int)(9 * sin(i)));
        }
        SDL_SetRenderDrawColor(r, 255, 255, 255, 255);
        SDL_RenderFillRect(r, &(SDL_Rect){250, 20 - br, br * 2 + 1, br * 2 + 1});

        SDL_RenderPresent(r);
        SDL_Delay(10);
    }
    IMG_Quit(); SDL_DestroyRenderer(r); SDL_DestroyWindow(w); SDL_Quit();
    return 0;
}