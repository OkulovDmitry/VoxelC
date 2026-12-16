#include "display.h"
#include <stdio.h>
#include <sys/ioctl.h>   // ioctl - спросить у системы параметры терминала
#include <unistd.h>      // STDOUT_FILENO - номер стандартного вывода
#include <time.h>

#define MIN_FRAME_MS 40  // максимальная частота кадров в консоли - нужно для контроля времени вывода видео

static int* prev_key;                 // что уже нарисовано - два числа на клетку
static int  prev_w = -1, prev_h = -1; // для какого размера экрана оно посчитано

static double now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000 + ts.tv_nsec / 1e6;
}


int display_init(int width, int height)
{
    (void)width;
    (void)height;

    setvbuf(stdout, NULL, _IOFBF, 1 << 20);   // полная буферизация, буфер 1 МБ

    printf("\x1b[2J\x1b[?25l");        // очистить экран и спрятать курсор

    return 0;         // пока что функция бесполезна, так как вывод идет в консоль
}

static void term_size(int* cols, int* rows)
{
    struct winsize ws;

    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_col > 0 && ws.ws_row > 0)
    {
        *cols = ws.ws_col;
        *rows = ws.ws_row;
    }
    else
    {
        *cols = 80;
        *rows = 24;
    }
}

// (ox, oy) - номер клетки экрана, (ow, oh) - сколько клеток экрана по ширине и высоте
static void avg_color(const Elem_t* vram, int width, int height, int ox, int oy, int ow, int oh, int* r, int* g, int* b)
{
    int x0 = ox * width  / ow,  x1 = (ox + 1) * width  / ow;  // границы блока по X
    int y0 = oy * height / oh, y1  = (oy + 1) * height / oh;  // границы блока по Y

    if (x1 <= x0) x1 = x0 + 1;
    if (y1 <= y0) y1 = y0 + 1;  // хотя бы 1 клетка

    int sr = 0, sg = 0, sb = 0;
    int n = 0;                  // счетчик учтенных клеток

    for (int y = y0; y < y1 && y < height; y++)
    {
        for (int x = x0; x < x1 && x < width; x++)
        {
            Elem_t v = vram[y * width + x];
            int c = (v >= 0 && v < PALETTE_SIZE) ? (int)v : 0;

            sr += my_palette[c].r;
            sg += my_palette[c].g;
            sb += my_palette[c].b;
            n++;
        }
    }

    if (n == 0) n = 1;
    *r = (int)(sr / n);
    *g = (int)(sg / n);
    *b = (int)(sb / n);
}

static void display_frame(const Elem_t* vram, int width, int height)
{
    int cols, rows;
    term_size(&cols, &rows);
    rows--;
    if (rows < 1) rows = 1;

    int out_w = cols;
    int out_h = height * out_w / width;

    if (out_h > rows * 2)
    {
        out_h = rows * 2;
        out_w = width * out_h / height;
    }

    if (out_w < 1)  out_w = 1;
    if (out_h < 2)  out_h = 2;

    out_h -= out_h % 2;

    printf("\x1b[H");                            // курсор в левый верхний угол, экран обновляется на месте

    int cell_rows = out_h / 2; // кусок экрана, который займет картинка

    if (out_w != prev_w || out_h != prev_h)
    {
        free(prev_key);
        prev_key = malloc((size_t)out_w * cell_rows * 2 * sizeof(int));
        if (prev_key == NULL) return;

        for (int i = 0; i < out_w * cell_rows * 2; i++) prev_key[i] = -1;

        prev_w = out_w;
        prev_h = out_h;
        printf("\x1b[2J");                          // очистить экран один раз
    }

    for (int cy = 0; cy < cell_rows; cy++)
    {
        int last_fg = -1, last_bg = -1;         // какой цвет сейчас включен
        int cur_x = -1, cur_y = -1;             // где сейчас курсор


        for (int cx = 0; cx < out_w; cx++)
        {
            int tr, tg, tb;    //  верхний пиксель клетки
            int br, bg, bb;    //  нижний пиксель  клетки

            avg_color(vram, width, height, cx, cy * 2,     out_w, out_h, &tr, &tg, &tb);
            avg_color(vram, width, height, cx, cy * 2 + 1, out_w, out_h, &br, &bg, &bb);

            int fg = (tr << 16) | (tg << 8) | tb;
            int bk = (br << 16) | (bg << 8) | bb;

            int* pk = &prev_key[2 * (cy * out_w + cx)];
            if (pk[0] == fg && pk[1] == bk) continue;   // клетка не изменилась, пропускаем
            pk[0] = fg;
            pk[1] = bk;

            if (cur_y != cy || cur_x != cx) printf("\x1b[%d;%dH", cy + 1, cx + 1);  // переставляем курсор в правильное место

            if (fg != last_fg)  // цвет текста = верхняя половина
            {
                printf("\x1b[38;2;%d;%d;%dm", tr, tg, tb);
                last_fg = fg;
            }
            if (bk != last_bg)  // цвет фона = нижняя половина
            {
                printf("\x1b[48;2;%d;%d;%dm", br, bg, bb);
                last_bg = bk;
            }

            fputs("\xE2\x96\x80", stdout);
            cur_x = cx + 1;
            cur_y = cy;
        }

        printf("\x1b[0m\n");         // сброс цвета в конце строки
    }
    fflush(stdout);
}

void display_show(const Elem_t* vram, int width, int height)
{
    static double last = 0.0;
    double now = now_ms();

    if (last != 0.0 && now - last < MIN_FRAME_MS) return; // рано, пропус кадра
    last = now;

    display_frame(vram, width, height);
}

int display_should_close(void)
{
    return 0;  // для консоли бесполезно
}

void  display_wait_close(const Elem_t* vram, int width, int height)
{
    display_frame(vram, width, height);
    // принудительный вывод последнего кадра
}

void display_close(void)
{
    printf("\x1b[0m\x1b[?25h"); // возвращаем курсор на место
    // для консоли ниче не закрываем
}