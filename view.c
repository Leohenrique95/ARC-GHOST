/*
 * ============================================================
 *  VIEW — Renderização ANSI nível arcade Nintendo
 * ============================================================
 *  Reescrito do zero para qualidade profissional. Tudo em C
 *  com ANSI puro (sem ncurses, sem dependência externa):
 *
 *  - Paredes com auto-tiling (cantos arredondados, T, blocos)
 *  - Pac-Man com 4 frames de animação e boca direcional
 *  - Fantasmas com indicador de direção, piscar branco no fim
 *  - Power pellet com respiração (radiance pulse)
 *  - Splash arcade com logo gigante e "Pressione ENTER"
 *  - Menu redesenhado com sombra 3D e seletor de mapas
 *  - HUD lateral em estilo arcade cabinet com:
 *      - Gauge gráfico do power-up (barra que diminui)
 *      - Combo grande, cards dos fantasmas com IA
 *      - Estruturas em tempo real (BST/AVL/Graph)
 *      - Barra de progresso de pellets
 *  - Bonus floats (+200, +400...) sobem suavemente
 *  - Animação de morte estendida (9 frames)
 *  - Tela de vitória com flash + benchmark de sorts
 *  - High Scores com pódio para top 3
 * ============================================================
 */

#include "pacman.h"

/* ======================== RESIZE DO TERMINAL ======================== */

#ifndef _WIN32
#include <sys/ioctl.h>
#endif

#define TERM_MIN_COLS  154
#define TERM_MIN_ROWS   38

static void terminal_get_size(int *cols, int *rows) {
#ifdef _WIN32
    CONSOLE_SCREEN_BUFFER_INFO csbi;
    if (GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE), &csbi)) {
        *cols = csbi.srWindow.Right  - csbi.srWindow.Left + 1;
        *rows = csbi.srWindow.Bottom - csbi.srWindow.Top  + 1;
    } else { *cols = 0; *rows = 0; }
#else
    struct winsize w;
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &w) == 0) {
        *cols = w.ws_col;
        *rows = w.ws_row;
    } else { *cols = 0; *rows = 0; }
#endif
}

static void terminal_resize(void) {
#ifdef _WIN32
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    SMALL_RECT rect = {0, 0, TERM_MIN_COLS - 1, TERM_MIN_ROWS - 1};
    COORD size = {TERM_MIN_COLS, TERM_MIN_ROWS};
    SetConsoleScreenBufferSize(hOut, size);
    SetConsoleWindowInfo(hOut, TRUE, &rect);
#else
    /* Sequência ANSI: pede ao terminal que se redimensione */
    printf("\033[8;%d;%dt", TERM_MIN_ROWS, TERM_MIN_COLS);
    fflush(stdout);
    sleep_ms(120); /* aguarda o terminal processar o resize */
#endif
}

static void terminal_check_and_warn(void) {
    int cols, rows;
    terminal_get_size(&cols, &rows);
    if (cols >= TERM_MIN_COLS && rows >= TERM_MIN_ROWS) return;

    /* Tamanho insuficiente mesmo após tentativa de resize */
    printf("\033[2J\033[H"); /* limpa tela */
    printf("\033[38;5;196;1m"); /* vermelho */
    printf("\n\n  ╔═══════════════════════════════════════════════════════════╗\n");
    printf(    "  ║                  TERMINAL FORA DO TAMNHO CORRETO!         ║\n");
    printf(    "  ╠═══════════════════════════════════════════════════════════╣\n");
    printf(    "  ║           Necessário : %3d colunas x %2d linhas            ║\n", TERM_MIN_COLS, TERM_MIN_ROWS);
    printf(    "  ║           Detectado  : %3d colunas x %2d linhas            ║\n", cols, rows);
    printf(    "  ╠═══════════════════════════════════════════════════════════╣\n");
    printf(    "  ║  Redimensione a janela utilizando CTRL e Scroll do Mouse  ║\n");
    printf(    "  ║      ou CTRL e botão +/- em seguida pressione ENTER       ║\n");
    printf(    "  ╚═══════════════════════════════════════════════════════════╝\n");
    printf("\033[0m\n");
    fflush(stdout);

    /* Aguarda o usuário ajustar e pressionar ENTER */
    while (1) {
        int c = getchar();
        if (c == '\r' || c == '\n') {
            terminal_get_size(&cols, &rows);
            if (cols >= TERM_MIN_COLS && rows >= TERM_MIN_ROWS) break;
            /* Ainda pequeno: mostra de novo */
            printf("\033[2J\033[H");
            printf("\033[38;5;196;1m  Tamanho atual: %d x %d — Ainda fora do tamanho correto, diminuia ainda mais e tecle ENTER\033[0m\n", cols, rows);
            fflush(stdout);
        }
    }
}

/* ======================== PLATAFORMA ======================== */

#ifndef _WIN32
static struct termios orig_termios;
#endif

void sleep_ms(int ms) {
#ifdef _WIN32
    Sleep(ms);
#else
    usleep(ms * 1000);
#endif
}

void enable_ansi(void) {
#ifdef _WIN32
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode = 0;
    GetConsoleMode(hOut, &mode);
    mode |= ENABLE_VIRTUAL_TERMINAL_PROCESSING;
    SetConsoleMode(hOut, mode);
    SetConsoleOutputCP(65001);
#endif
}

#ifndef _WIN32
static int _kb_buf = -1;
static int _kb_has =  0;
#endif

int kbhit_custom(void) {
#ifdef _WIN32
    return _kbhit();
#else
    if (_kb_has) return 1;
    unsigned char c;
    int n = (int)read(STDIN_FILENO, &c, 1);
    if (n == 1) { _kb_buf = (int)c; _kb_has = 1; return 1; }
    return 0;
#endif
}

int getch_custom(void) {
#ifdef _WIN32
    return _getch();
#else
    if (_kb_has) { _kb_has = 0; return _kb_buf; }
    unsigned char c;
    int n = (int)read(STDIN_FILENO, &c, 1);
    return (n == 1) ? (int)c : -1;
#endif
}

int manhattan(int x1, int y1, int x2, int y2) {
    return abs(x1 - x2) + abs(y1 - y2);
}

/* ======================== TERMINAL ======================== */

static void move_cursor(int x, int y) { printf("\033[%d;%dH", y + 1, x + 1); }
static void hide_cursor(void)         { printf("\033[?25l"); }
static void show_cursor(void)         { printf("\033[?25h"); }
static void reset_cursor(void)        { printf("\033[H"); }

void view_clear(void) { printf("\033[2J\033[H"); }
void view_flush(void) { fflush(stdout); }

void view_init(void) {
    enable_ansi();
    setvbuf(stdout, NULL, _IOFBF, 1 << 20);
    terminal_resize();               /* tenta redimensionar automaticamente */
    terminal_check_and_warn();       /* verifica e avisa se ainda for pequeno */
#ifndef _WIN32
    tcgetattr(STDIN_FILENO, &orig_termios);
    struct termios raw = orig_termios;
    raw.c_lflag &= ~(ICANON | ECHO);
    raw.c_cc[VMIN] = 0;
    raw.c_cc[VTIME] = 0;
    tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw);
    fcntl(STDIN_FILENO, F_SETFL, O_NONBLOCK);
#endif
    hide_cursor();
    printf("\033[40m"); /* fundo preto */
}

void view_cleanup(void) {
    show_cursor();
    printf(CLR_RESET "\033[49m");
#ifndef _WIN32
    tcsetattr(STDIN_FILENO, TCSAFLUSH, &orig_termios);
#endif
}

/* ======================== PRIMITIVAS ======================== */

static void print_abs(int col, int row, const char *color, const char *str) {
    move_cursor(col, row);
    printf("%s%s%s", color, str, CLR_RESET);
}

static void clear_rect(int col, int row, int w, int h) {
    for (int dy = 0; dy < h; dy++) {
        move_cursor(col, row + dy);
        for (int dx = 0; dx < w; dx++) printf(" ");
    }
}

/* ======================== AUTO-TILING DA PAREDE ======================== */
/*
 * O tile da parede é escolhido com base nos vizinhos cardeais.
 * Resultado: cantos arredondados, blocos sólidos e linhas — o
 * labirinto fica parecido com o gabinete original do Pac-Man,
 * em vez de "▓▓" repetido.
 */

static int is_wall_or_door(GameModel *m, int x, int y) {
    if (x < 0 || x >= MAP_W || y < 0 || y >= MAP_H) return 1; /* fora = parede */
    int t = m->grid[y][x];
    return (t == TILE_WALL || t == TILE_DOOR);
}

static const char *wall_glyph(GameModel *m, int x, int y) {
    int u = is_wall_or_door(m, x, y - 1);
    int d = is_wall_or_door(m, x, y + 1);
    int l = is_wall_or_door(m, x - 1, y);
    int r = is_wall_or_door(m, x + 1, y);

    /* Núcleo: cercado em todos os lados → bloco sólido */
    if (u && d && l && r) return "██";

    /* Lados (T-junções) → bloco sólido pra vedar */
    if (u && d && (l || r)) return "██";
    if (l && r && (u || d)) return "██";

    /* Cantos arredondados (estilo arcade) */
    if (d && r && !u && !l) return "╭─";
    if (d && l && !u && !r) return "─╮";
    if (u && r && !d && !l) return "╰─";
    if (u && l && !d && !r) return "─╯";

    /* Linhas finas isoladas */
    if (l && r) return "──";
    if (u && d) return "││";

    /* Ponta única */
    if (l)         return "─ ";
    if (r)         return " ─";
    if (u || d)    return "││";

    return "██";
}

/* ======================== CÉLULAS DO MAPA ======================== */

void view_draw_cell(GameModel *m, int x, int y) {
    int tile = m->grid[y][x];
    int sx = OFFSET_X + x * CELL_W;
    int sy = OFFSET_Y + y;
    move_cursor(sx, sy);

    switch (tile) {
        case TILE_WALL: {
            const char *g = wall_glyph(m, x, y);
            printf("%s%s%s", CLR_WALL, g, CLR_RESET);
            break;
        }
        case TILE_PELLET:
            printf("%s ·%s", CLR_PELLET, CLR_RESET);
            break;
        case TILE_POWER: {
            /* Power pellet "respira" em 4 fases visuais */
            int ph = (m->frame_count / 3) % 8;
            const char *glyph; const char *color;
            if      (ph < 2) { glyph = " •"; color = CLR_POWER; }
            else if (ph < 4) { glyph = " ●"; color = CLR_POWER; }
            else if (ph < 6) { glyph = " ◉"; color = CLR_ORANGE; }
            else             { glyph = " ●"; color = CLR_POWER; }
            printf("%s%s%s", color, glyph, CLR_RESET);
            break;
        }
        case TILE_DOOR:
            printf("%s══%s", CLR_DOOR, CLR_RESET);
            break;
        default:
            printf("  ");
            break;
    }
}

void view_draw_map(GameModel *m) {
    for (int y = 0; y < MAP_H; y++)
        for (int x = 0; x < MAP_W; x++)
            view_draw_cell(m, x, y);

    /* Moldura externa em estilo arcade cabinet */
    int left   = OFFSET_X - 2;
    int top    = OFFSET_Y - 1;
    int right  = OFFSET_X + MAP_W * CELL_W;
    int bottom = OFFSET_Y + MAP_H;

    move_cursor(left, top);
    printf("%s╔", CLR_WALL_HI);
    for (int i = 0; i < MAP_W * CELL_W + 2; i++) printf("═");
    printf("╗%s", CLR_RESET);

    for (int row = top + 1; row < bottom + 1; row++) {
        move_cursor(left,      row);  printf("%s║%s", CLR_WALL_HI, CLR_RESET);
        move_cursor(right + 1, row);  printf("%s║%s", CLR_WALL_HI, CLR_RESET);
    }

    move_cursor(left, bottom + 1);
    printf("%s╚", CLR_WALL_HI);
    for (int i = 0; i < MAP_W * CELL_W + 2; i++) printf("═");
    printf("╝%s", CLR_RESET);
}

/* ======================== ENTIDADES — PAC-MAN ======================== */

static const char *pacman_sprite(GameModel *m) {
    int anim = (m->frame_count / 3) % 4;
    int dx = m->current_dx, dy = m->current_dy;
    if (dx == 0 && dy == 0) dx = 1; /* parado: olha p/ direita */

    if (anim == 0) return "●●";

    if (anim == 1 || anim == 3) {
        if (dx > 0)  return "ᗧ•";
        if (dx < 0)  return "•ᗤ";
        if (dy < 0)  return "ᗢ ";
        return "ᗣ ";
    }

    if (dx > 0)  return "ᗧ ";
    if (dx < 0)  return " ᗤ";
    if (dy < 0)  return "ᗢ ";
    return "ᗣ ";
}

/* ======================== ENTIDADES — FANTASMAS ======================== */

static const char *ghost_sprite(Ghost *g, int frame) {
    if (g->vulnerable) {
        return (frame % 6 < 3) ? "ᗣ▒" : "◌◌";
    }
    if (g->e.dx > 0)  return "ᗣ›";
    if (g->e.dx < 0)  return "‹ᗣ";
    if (g->e.dy < 0)  return "ᗣˆ";
    if (g->e.dy > 0)  return "ᗣˇ";
    return "ᗣ ";
}

static const char *ghost_color(int i, Ghost *g, int frame) {
    if (g->vulnerable) {
        return (frame % 8 < 4) ? CLR_VULN : CLR_VULN2;
    }
    switch (i) {
        case 0: return CLR_BLINKY;
        case 1: return CLR_PINKY;
        case 2: return CLR_INKY;
        case 3: return CLR_CLYDE;
    }
    return CLR_RESET;
}

void view_draw_entities(GameModel *m) {
    for (int i = 0; i < GHOSTS; i++) {
        if (m->ghosts[i].in_house && m->ghosts[i].release_timer > 0) continue;
        Ghost *g = &m->ghosts[i];
        move_cursor(OFFSET_X + g->e.x * CELL_W, OFFSET_Y + g->e.y);
        printf("%s%s%s", ghost_color(i, g, m->frame_count),
               ghost_sprite(g, m->frame_count), CLR_RESET);
    }
    move_cursor(OFFSET_X + m->pacman.x * CELL_W, OFFSET_Y + m->pacman.y);
    printf("%s%s%s", CLR_PACMAN, pacman_sprite(m), CLR_RESET);
}

void view_erase_entities(GameModel *m) {
    view_draw_cell(m, m->pacman.x, m->pacman.y);
    for (int i = 0; i < GHOSTS; i++) {
        if (m->ghosts[i].in_house && m->ghosts[i].release_timer > 0) continue;
        view_draw_cell(m, m->ghosts[i].e.x, m->ghosts[i].e.y);
    }
}

/* ======================== HEADER SUPERIOR ======================== */

static void view_draw_header(GameModel *m) {
    int center = OFFSET_X + MAP_W * CELL_W / 2;

    /* 1UP */
    move_cursor(OFFSET_X, 1);
    printf("%s 1UP %s", CLR_DIM, CLR_RESET);
    move_cursor(OFFSET_X + 1, 2);
    printf("%s%6d%s", CLR_SCORE, m->score, CLR_RESET);

    /* HIGH SCORE central */
    move_cursor(center - 6, 1);
    printf("%sHIGH SCORE%s", CLR_DIM, CLR_RESET);
    move_cursor(center - 3, 2);
    printf("%s%6d%s", CLR_TITLE, m->high_score, CLR_RESET);

    /* NIVEL à direita */
    int right = OFFSET_X + MAP_W * CELL_W - 8;
    move_cursor(right, 1);
    printf("%sNIVEL%s", CLR_DIM, CLR_RESET);
    move_cursor(right + 1, 2);
    printf("%s  %02d %s", CLR_CYAN, m->level, CLR_RESET);

    /* Separador fino */
    move_cursor(OFFSET_X - 2, 3);
    printf("%s", CLR_DIM2);
    for (int i = 0; i < MAP_W * CELL_W + 4; i++) printf("─");
    printf("%s", CLR_RESET);

    /* Linha de vidas + badge auto-play */
    move_cursor(OFFSET_X, 4);
    for (int i = 0; i < MAP_W * CELL_W; i++) printf(" ");
    move_cursor(OFFSET_X, 4);
    printf("%sVIDAS%s ", CLR_DIM, CLR_RESET);
    for (int i = 0; i < m->lives - 1 && i < 5; i++)
        printf("%sᗧ %s", CLR_PACMAN, CLR_RESET);

    if (m->auto_play) {
        move_cursor(center - 7, 4);
        int blink = (m->frame_count / 8) % 2;
        if (blink)
            printf("%s ▶ AUTO-PLAY ◀ %s", CLR_AUTO_TAG, CLR_RESET);
        else
            printf("%s   AUTO-PLAY   %s", CLR_GREEN, CLR_RESET);
    }
}

/* ======================== PAINEL LATERAL (arcade cabinet) ======================== */

#define PANEL_X  (OFFSET_X + MAP_W * CELL_W + 4)
#define PANEL_W  22

static void panel_top(int row) {
    move_cursor(PANEL_X, row);
    printf("%s╭", CLR_PANEL_BORDER);
    for (int i = 0; i < PANEL_W - 2; i++) printf("─");
    printf("╮%s", CLR_RESET);
}

static void panel_bottom(int row) {
    move_cursor(PANEL_X, row);
    printf("%s╰", CLR_PANEL_BORDER);
    for (int i = 0; i < PANEL_W - 2; i++) printf("─");
    printf("╯%s", CLR_RESET);
}

static void panel_sep(int row) {
    move_cursor(PANEL_X, row);
    printf("%s├", CLR_PANEL_BORDER);
    for (int i = 0; i < PANEL_W - 2; i++) printf("─");
    printf("┤%s", CLR_RESET);
}

static void panel_text(int row, const char *color, const char *text) {
    move_cursor(PANEL_X, row);
    printf("%s│%s", CLR_PANEL_BORDER, CLR_RESET);
    move_cursor(PANEL_X + 1, row);
    printf("                    "); /* limpa */
    move_cursor(PANEL_X + 2, row);
    printf("%s%s%s", color, text, CLR_RESET);
    move_cursor(PANEL_X + PANEL_W - 1, row);
    printf("%s│%s", CLR_PANEL_BORDER, CLR_RESET);
}

static void panel_header(int row, const char *text) {
    move_cursor(PANEL_X, row);
    printf("%s│%s", CLR_PANEL_BORDER, CLR_RESET);
    move_cursor(PANEL_X + 1, row);
    printf("%s%s", CLR_SEL_BG, CLR_PANEL_HDR);
    int len = (int)strlen(text);
    int pad = (PANEL_W - 2 - len) / 2;
    if (pad < 0) pad = 0;
    for (int i = 0; i < pad; i++) printf(" ");
    printf("%s", text);
    int rem = PANEL_W - 2 - pad - len;
    if (rem < 0) rem = 0;
    for (int i = 0; i < rem; i++) printf(" ");
    printf("%s", CLR_RESET);
    move_cursor(PANEL_X + PANEL_W - 1, row);
    printf("%s│%s", CLR_PANEL_BORDER, CLR_RESET);
}

/* Gauge horizontal (barra que vai diminuindo) */
static void panel_gauge(int row, const char *label, int value, int max, const char *color) {
    move_cursor(PANEL_X, row);
    printf("%s│%s ", CLR_PANEL_BORDER, CLR_RESET);
    printf("%s%-5s%s ", CLR_DIM, label, CLR_RESET);

    int bar_w = PANEL_W - 10;
    int filled = (max > 0) ? (value * bar_w) / max : 0;
    if (filled < 0)      filled = 0;
    if (filled > bar_w)  filled = bar_w;

    printf("%s", color);
    for (int i = 0; i < filled; i++)         printf("█");
    printf("%s", CLR_DIM2);
    for (int i = filled; i < bar_w; i++)     printf("░");
    printf("%s ", CLR_RESET);

    move_cursor(PANEL_X + PANEL_W - 1, row);
    printf("%s│%s", CLR_PANEL_BORDER, CLR_RESET);
}

/* Card de fantasma: cor + sprite + nome + algoritmo */
static void panel_ghost_card(int row, const char *clr, const char *name, const char *ai) {
    move_cursor(PANEL_X, row);
    printf("%s│%s ", CLR_PANEL_BORDER, CLR_RESET);
    printf("%sᗣ%s %s%-7s%s %s%-8s%s",
           clr, CLR_RESET,
           clr, name, CLR_RESET,
           CLR_DIM, ai, CLR_RESET);
    move_cursor(PANEL_X + PANEL_W - 1, row);
    printf("%s│%s", CLR_PANEL_BORDER, CLR_RESET);
}

void view_draw_side_panel(GameModel *m) {
    int r = OFFSET_Y - 1;

    panel_top(r++);
    panel_header(r++, "ARC GHOST");
    panel_sep(r++);

    /* ---- Power gauge ---- */
    panel_header(r++, "FOME DE FANTASMAS");
    if (m->power_timer > 0) {
        char buf[48];
        snprintf(buf, sizeof(buf), "%2ds restante", m->power_timer / 12);
        panel_text(r++, CLR_POWER, buf);
        panel_gauge(r++, "TEMPO", m->power_timer, POWER_TIME, CLR_POWER);
    } else {
        panel_text(r++, CLR_DIM, "inativo");
        panel_gauge(r++, "TEMPO", 0, POWER_TIME, CLR_POWER);
    }
    panel_sep(r++);

    /* ---- Combo grande ---- */
    {
        panel_header(r++, "COMBO");
        char buf[48];
        if (m->ghost_eat_combo > 0)
            snprintf(buf, sizeof(buf), " x%d  +%d pts",
                     m->ghost_eat_combo, 200 << (m->ghost_eat_combo - 1));
        else
            snprintf(buf, sizeof(buf), " x0  (sem combo)");
        panel_text(r++, m->ghost_eat_combo > 0 ? CLR_ORANGE : CLR_DIM, buf);
    }
    panel_sep(r++);

    /* ---- Cards dos fantasmas ---- */
    panel_header(r++, "FANTASMAS / IA");
    panel_ghost_card(r++, CLR_BLINKY, "Blinky", "Dijkstra");
    panel_ghost_card(r++, CLR_PINKY,  "Pinky",  "BFS");
    panel_ghost_card(r++, CLR_INKY,   "Inky",   "DFS");
    panel_ghost_card(r++, CLR_CLYDE,  "Clyde",  "Manhatt.");
    panel_sep(r++);

    /* ---- Estruturas ---- */
    panel_header(r++, "ESTRUTURAS");
    {
        char buf[48];
        snprintf(buf, sizeof(buf), "BST  h=%-2d  n=%-3d",
                 bst_height(m->score_tree), bst_count(m->score_tree));
        panel_text(r++, CLR_CYAN, buf);

        snprintf(buf, sizeof(buf), "AVL  h=%-2d  b=%-2d",
                 avl_height(m->powerup_tree), avl_balance_factor(m->powerup_tree));
        panel_text(r++, CLR_CYAN, buf);

        int edges = 0;
        if (m->maze_graph) {
            for (int i = 0; i < m->maze_graph->num_vertices; i++) {
                AdjNode *cur = m->maze_graph->adj_list[i];
                while (cur) { edges++; cur = cur->next; }
            }
        }
        snprintf(buf, sizeof(buf), "Graph  E=%-4d", edges);
        panel_text(r++, CLR_CYAN, buf);
    }
    panel_sep(r++);

    /* ---- DOTS ---- */
    panel_header(r++, "FOME");
    panel_gauge(r++, "MAP",
                m->total_pellets - m->pellets_left,
                m->total_pellets > 0 ? m->total_pellets : 1,
                CLR_PELLET);
    {
        char buf[48];
        snprintf(buf, sizeof(buf), "restam: %d", m->pellets_left);
        panel_text(r++, CLR_PELLET, buf);
    }
    panel_sep(r++);

    /* ---- Auto-play stats ---- */
    if (m->auto_play) {
        panel_header(r++, "AUTO-GAME");
        char buf[48];
        snprintf(buf, sizeof(buf), "pellets:  %3d", m->auto_pellets_eaten);
        panel_text(r++, CLR_AUTO_TAG, buf);
        snprintf(buf, sizeof(buf), "ghosts :  %3d", m->auto_ghosts_eaten);
        panel_text(r++, CLR_AUTO_TAG, buf);
        char st[16];
        strncpy(st, m->auto_status, 14); st[14] = '\0';
        snprintf(buf, sizeof(buf), "modo: %s", st);
        panel_text(r++, CLR_GREEN, buf);
        panel_sep(r++);
    }

    /* ---- Atalhos ---- */
    panel_header(r++, "CONTROLES");
    panel_text(r++, CLR_DIM, "WASD/setas mover");
    panel_text(r++, CLR_DIM, "P  pausar");
    panel_text(r++, CLR_DIM, "Q  sair");

    panel_bottom(r);
}

void view_draw_hud(GameModel *m) {
    view_draw_header(m);
    view_draw_side_panel(m);
}

/* ======================== MENSAGENS NO MAPA ======================== */

void view_draw_ready(void) {
    int col = OFFSET_X + (MAP_W * CELL_W / 2) - 6;
    int row = OFFSET_Y + 17;
    move_cursor(col, row);
    printf("%s┌────────────┐%s", CLR_READY, CLR_RESET);
    move_cursor(col, row + 1);
    printf("%s│   READY!   │%s", CLR_READY, CLR_RESET);
    move_cursor(col, row + 2);
    printf("%s└────────────┘%s", CLR_READY, CLR_RESET);
}

void view_clear_ready(void) {
    int col = OFFSET_X + (MAP_W * CELL_W / 2) - 6;
    int row = OFFSET_Y + 17;
    for (int dy = 0; dy < 3; dy++) {
        move_cursor(col, row + dy);
        printf("              ");
    }
}

/* ======================== ANIMAÇÃO DE MORTE ======================== */

void view_draw_death_anim(GameModel *m, int frame) {
    const char *frames[] = {
        "ᗧ ", "◔ ", "◑ ", "◕ ", "● ", "◉ ", "○ ", "· ", "  "
    };
    int idx = frame / 2;
    if (idx >= 9) idx = 8;
    const char *colors[] = {
        CLR_PACMAN, CLR_PACMAN, CLR_PACMAN_SHADOW, CLR_ORANGE,
        CLR_ORANGE, CLR_GAMEOVER, CLR_GAMEOVER, CLR_DIM, CLR_DIM
    };
    move_cursor(OFFSET_X + m->pacman.x * CELL_W, OFFSET_Y + m->pacman.y);
    printf("%s%s%s", colors[idx], frames[idx], CLR_RESET);
}

/* ======================== BONUS FLOATS ======================== */

void view_draw_bonus(GameModel *m) {
    if (m->bonus_timer <= 0 || m->bonus_points <= 0) return;
    int sx = OFFSET_X + m->bonus_x * CELL_W;
    int sy = OFFSET_Y + m->bonus_y - (6 - m->bonus_timer) / 2;
    if (sy < OFFSET_Y) sy = OFFSET_Y;
    move_cursor(sx, sy);
    const char *col = (m->bonus_points >= 800)  ? CLR_TITLE :
                      (m->bonus_points >= 400)  ? CLR_ORANGE :
                      (m->bonus_points >= 200)  ? CLR_CYAN :
                                                  CLR_GREEN;
    printf("%s+%d%s", col, m->bonus_points, CLR_RESET);
}

void view_draw_game(GameModel *m) {
    reset_cursor();
    view_draw_map(m);
    view_draw_hud(m);
    view_draw_entities(m);
    view_flush();
}

/* ======================== CAIXAS DECORATIVAS ======================== */

static void draw_box_double(int col, int row, int w, int h, const char *color) {
    move_cursor(col, row);
    printf("%s╔", color);
    for (int i = 0; i < w - 2; i++) printf("═");
    printf("╗%s", CLR_RESET);

    for (int r = row + 1; r < row + h - 1; r++) {
        move_cursor(col, r);             printf("%s║%s", color, CLR_RESET);
        move_cursor(col + w - 1, r);     printf("%s║%s", color, CLR_RESET);
    }

    move_cursor(col, row + h - 1);
    printf("%s╚", color);
    for (int i = 0; i < w - 2; i++) printf("═");
    printf("╝%s", CLR_RESET);
}

static void draw_box_round(int col, int row, int w, int h, const char *color) {
    move_cursor(col, row);
    printf("%s╭", color);
    for (int i = 0; i < w - 2; i++) printf("─");
    printf("╮%s", CLR_RESET);

    for (int r = row + 1; r < row + h - 1; r++) {
        move_cursor(col, r);             printf("%s│%s", color, CLR_RESET);
        move_cursor(col + w - 1, r);     printf("%s│%s", color, CLR_RESET);
    }

    move_cursor(col, row + h - 1);
    printf("%s╰", color);
    for (int i = 0; i < w - 2; i++) printf("─");
    printf("╯%s", CLR_RESET);
}

/* Caixa com sombra (efeito 3D) — usada em menu/splash/scores/help */
static void draw_box_shadow(int col, int row, int w, int h) {
    /* Sombra abaixo/direita */
    for (int r = row + 1; r < row + h; r++) {
        move_cursor(col + w, r);
        printf("%s ▓%s", CLR_DIM2, CLR_RESET);
    }
    move_cursor(col + 1, row + h);
    printf("%s", CLR_DIM2);
    for (int i = 0; i < w + 1; i++) printf("▓");
    printf("%s", CLR_RESET);

    draw_box_double(col, row, w, h, CLR_WALL_HI);
    if (w >= 6 && h >= 6)
        draw_box_round(col + 1, row + 1, w - 2, h - 2, CLR_PANEL_BORDER);
}

static void draw_divider(int col, int row, int w) {
    move_cursor(col, row);
    printf("%s╠", CLR_WALL_HI);
    for (int i = 0; i < w - 2; i++) printf("═");
    printf("╣%s", CLR_RESET);
}

/* ======================== SPLASH ARCADE ======================== */
/*
 * Tela inicial estilo arcade clássico: logo gigante, tabela de
 * pontos, atract-mode (Pac-Man fugindo dos fantasmas) e
 * "PRESSIONE ENTER" piscando. Qualquer tecla avança ao menu.
 */
void view_draw_splash(GameModel *m) {
    static int drawn = 0;
    
    if (!drawn) {
        view_clear();
        drawn = 1;
        reset_cursor();
    }

    int W = 74, H = 28;
    int bx = 4, by = 1;
    
    if (!drawn) {
        draw_box_shadow(bx, by, W, H);

        /* Logo centralizado */
        int cy = by + 3;
        int logo_x = bx + (W - 60) / 2 - 4;
        print_abs(logo_x, cy,   CLR_GAMEOVER,  " █████╗ ██████╗  ██████╗   ██████╗ ██╗  ██╗ ██████╗ ███████╗████████╗");
        print_abs(logo_x, cy+1, CLR_GAMEOVER,  "██╔══██╗██╔══██╗██╔════╝  ██╔════╝ ██║  ██║██╔═══██╗██╔════╝╚══██╔══╝");
        print_abs(logo_x, cy+2, CLR_GAMEOVER,  "███████║██████╔╝██║       ██║  ███╗███████║██║   ██║███████╗   ██║   ");
        print_abs(logo_x, cy+3, CLR_CLYDE,     "██╔══██║██╔══██╗██║       ██║   ██║██╔══██║██║   ██║╚════██║   ██║   ");
        print_abs(logo_x, cy+4, CLR_CLYDE,     "██║  ██║██║  ██║╚██████╗  ╚██████╔╝██║  ██║╚██████╔╝███████║   ██║   ");
        print_abs(logo_x, cy+5, CLR_CLYDE,     "╚═╝  ╚═╝╚═╝  ╚═╝ ╚═════╝   ╚═════╝ ╚═╝  ╚═╝ ╚═════╝ ╚══════╝   ╚═╝   ");

        /* Subtítulo */
        {
            const char *sub1 = "ARCADE  CLASSIC";
            const char *sub2 = "LH Version  ·  Estruturas de Dados";
            print_abs(bx + (W - 38) / 2, cy + 7, CLR_SUBTITLE, sub1);
            print_abs(bx + (W - 34) / 2, cy + 8, CLR_DIM,      sub2);
        }

        /* Tabela de pontuação */
        int sy = by + 15;
        print_abs(bx + (W - 46) / 2, sy, CLR_DIM,
                  "─────────────  PONTUAÇÃO  ─────────────");

        int px = bx + 8;
        print_abs(px,      sy+1, CLR_PELLET, "·");
        print_abs(px + 3,  sy+1, CLR_DIM,    "10 PTS");
        print_abs(px,      sy+2, CLR_POWER,  "●");
        print_abs(px + 3,  sy+2, CLR_DIM,    "50 PTS");

        print_abs(px + 18, sy+1, CLR_BLINKY, "ᗣ");
        print_abs(px + 21, sy+1, CLR_DIM,    "200 PTS");
        print_abs(px + 18, sy+2, CLR_PINKY,  "ᗣ");
        print_abs(px + 21, sy+2, CLR_DIM,    "400 PTS");

        print_abs(px + 38, sy+1, CLR_INKY,   "ᗣ");
        print_abs(px + 41, sy+1, CLR_DIM,    "800 PTS");
        print_abs(px + 38, sy+2, CLR_CLYDE,  "ᗣ");
        print_abs(px + 41, sy+2, CLR_DIM,    "1600 PTS");
    }

    /* Atract mode: Pac-Man perseguido por fantasmas */
int aw = W - 12;
int ay = by + H - 5;
int pac_i = (m->frame_count / 2) % aw;

move_cursor(bx + 4, ay);

for (int i = 0; i < W - 8; i++) {
    if (i == pac_i) {
        const char *sp = ((m->frame_count / 3) % 2) ? "ᗧ" : "●";
        printf("%s%s%s", CLR_PACMAN, sp, CLR_RESET);
    } else if (i > pac_i && i < aw) {
        printf("%s·%s", CLR_PELLET, CLR_RESET);
    } else {
        printf(" ");
    }
}

    /* "PRESSIONE ENTER" piscando */
    int blink = (m->frame_count / 10) % 2;
    int press_y = by + H - 3;
    move_cursor(bx + 4, press_y);
    for (int i = 0; i < W - 8; i++) printf(" ");
    if (blink) {
        const char *msg = "▶  PRESSIONE  ENTER  PARA  COMECAR  ◀";
        move_cursor(bx + (W - 37) / 2, press_y);
        printf("%s%s%s", CLR_TITLE, msg, CLR_RESET);
    }

    view_flush();
    m->frame_count++;
}

/* ======================== MENU PRINCIPAL (com seletor de mapas) ======================== */

static void menu_item_styled(int x, int y, int selected, const char *text, const char *hotkey, int width) {
    (void)hotkey;

    move_cursor(x, y);

    if (selected) {
        printf("%s▶  %s%-*s%s",
               CLR_SEL_BG,
               CLR_TITLE,
               width,
               text,
               CLR_RESET);
    } else {
        printf("   %s%-*s%s",
               CLR_SUBTITLE,
               width,
               text,
               CLR_RESET);
    }
}

void view_draw_menu(GameModel *m) {
    static int drawn = 0;
    if (m->frame_count == 0) drawn = 0; /* reseta quando o jogo reinicia */
    static int last_sel  = -1;
    static int last_map  = -1;
    static int last_blink = -1;
    static int last_anim  = -1;
    if (m->frame_count == 0) {
    drawn = 0;
    last_sel = -1;
    last_map = -1;
    last_blink = -1;
    }

    int bx = 3, by = 1;
    int bw = 78, bh = 38;

    if (!drawn) {
        view_clear();
        draw_box_shadow(bx, by, bw, bh);
    }

    /* ── Logo ARC GHOST gigante (centralizado) ── */
    int cy = by + 2;
    int logo_x = bx + (bw - 60) / 2 - 4;
    if (!drawn) {
        print_abs(logo_x, cy,   CLR_GAMEOVER,  " █████╗ ██████╗  ██████╗   ██████╗ ██╗  ██╗ ██████╗ ███████╗████████╗");
        print_abs(logo_x, cy+1, CLR_GAMEOVER,  "██╔══██╗██╔══██╗██╔════╝  ██╔════╝ ██║  ██║██╔═══██╗██╔════╝╚══██╔══╝");
        print_abs(logo_x, cy+2, CLR_GAMEOVER,  "███████║██████╔╝██║       ██║  ███╗███████║██║   ██║███████╗   ██║   ");
        print_abs(logo_x, cy+3, CLR_CLYDE,     "██╔══██║██╔══██╗██║       ██║   ██║██╔══██║██║   ██║╚════██║   ██║   ");
        print_abs(logo_x, cy+4, CLR_CLYDE,     "██║  ██║██║  ██║╚██████╗  ╚██████╔╝██║  ██║╚██████╔╝███████║   ██║   ");
        print_abs(logo_x, cy+5, CLR_CLYDE,     "╚═╝  ╚═╝╚═╝  ╚═╝ ╚═════╝   ╚═════╝ ╚═╝  ╚═╝ ╚═════╝ ╚══════╝   ╚═╝   ");
    }

    /* Sub título + HI-SCORE */
    cy += 7;
    if (!drawn) {
        const char *sub = "LH Version · Estruturas de Dados";
        int slen = (int)strlen(sub) - 4; /* compensar UTF-8 do · */
        print_abs(bx + (bw - slen) / 2, cy, CLR_DIM, sub);
    }

/* Atract animado: Pac-Man comendo pellets */
cy += 2;
{
    int ax = bx + 6;
    int ay = cy;
    int w = bw - 12;
    int pac_i = (m->frame_count / 2) % w;

    if (pac_i != last_anim || !drawn) {
        last_anim = pac_i;

        move_cursor(ax, ay);
        for (int i = 0; i < w; i++) {
            if (i == pac_i) {
                const char *sp = ((m->frame_count / 3) % 2) ? "ᗧ" : "●";
                printf("%s%s%s", CLR_PACMAN, sp, CLR_RESET);
            } else if (i > pac_i) {
                printf("%s·%s", CLR_PELLET, CLR_RESET);
            } else {
                printf(" ");
            }
        }
    }
}

    /* Divisor */
    cy += 2;
    if (!drawn) draw_divider(bx, cy, bw);

    /* ── SELETOR DE MAPA + PREVIEW (lado a lado) ── */
    cy += 2;
const char *maps[MAP_COUNT] = {
        /* Mapas originais */
        "Classico", "Arena aberta", "Tuneis multiplos", "Labirinto duro",
        /* Novos mapas */
        "A Fortaleza", "A Ampulheta", "Grade Manhattan", "Rota de Fuga",
        "Aleatorio"
    };
    const char *descs[MAP_COUNT] = {
        "Equilibrado, fiel ao layout original.",
        "Mais espaco aberto pra correr e reagir.",
        "Multiplos tuneis e atalhos surpresa.",
        "Mais paredes, curvas e risco. Avancado.",
        "Centro blindado. De voltas longas p/ fugir.",
        "Afunila no meio. Cuidado com emboscadas.",
        "Muitos cruzamentos. Teste duro para a IA.",
        "Corredores sem saida. Risco e recompensa.",
        "Layout surpresa a cada partida."
    };
    
    /* Mini-previews ASCII (4 linhas x ~17 chars) */
    const char *preview[MAP_COUNT][4] = {
        /* 0: Classico */
        {"#######  ########",
         "#.....#  #.....#",
         "#.###.####.###.#",
         "#######  ########"},
        /* 1: Arena aberta */
        {"#...............#",
         "#  o  . .  o    #",
         "#... + + + +  ..#",
         "#...............#"},
        /* 2: Labirinto duro */
        {"#####  ##  ## ###",
         "#...#  ..  #..  #",
         "###.#  ##  #.####",
         "#...#  ##     ..#"},
        /* 3: A Fortaleza */
        {"#######---#######",
         "#.......#.......#",
         "#.#####...#####.#",
         "#.#...##o##...#.#"},
        /* 4: A Ampulheta */
        {"#...............#",
         "#.###.......###.#",
         "#...##..-..##...#",
         "###...##o##...###"},
        /* 5: Grade Manhattan */
        {"#.##.##.o.##.##.#",
         "#...............#",
         "#.##.##.-.##.##.#",
         "#...............#"},
        /* 6: Rota de Fuga */
        {"#o.............o#",
         "#.#############.#",
         "#.......-.......#",
         "#######...#######"},
        /* 7: Aleatório */
        {"#.#.#.#.#.#.#.#.",
          ".#.#.#.#.#.#.#.#",
          "#.#.#.#.#.#.#.#.",
          ".#.#.#.#.#.#.#.#"}
    };
    

    if (!drawn) print_abs(bx + 4, cy, CLR_GREEN, "▼ MAPA");
    if (!drawn) print_abs(bx + bw/2 + 4, cy, CLR_GREEN, "▼ VISAO GERAL");

    /* Esquerda: seleção do mapa, sempre redesenha quando muda */
    if (!drawn || m->map_selected != last_map) {
        last_map = m->map_selected;
        clear_rect(bx + 4, cy + 1, bw - 8, 6);

        /* Mini-preview na esquerda */
        for (int i = 0; i < 4; i++) {
            move_cursor(bx + 4, cy + 1 + i);
            int safe_idx = m->map_selected < 8 ? m->map_selected : 0;
            const char *line = preview[safe_idx][i];
            for (const char *p = line; *p; p++) {
                char c = *p;
                if (c == '#') {
                    printf("%s█%s", CLR_WALL, CLR_RESET);
                } else if (c == '.') {
                    printf("%s·%s", CLR_PELLET, CLR_RESET);
                } else if (c == 'o' || c == '+' || c == '*') {
                    printf("%s●%s", CLR_POWER, CLR_RESET);
                } else if (c == '-') {
                    printf("%s═%s", CLR_DOOR, CLR_RESET);
                } else {
                    putchar(' ');
                }
            }
            if (m->map_selected == 8) {
            move_cursor(bx + 4, cy + 1);
            printf("%s?  ?  ?  ?  ?%s", CLR_DIM, CLR_RESET);
            move_cursor(bx + 4, cy + 2);
            printf("%s  SURPRESA!  %s", CLR_TITLE, CLR_RESET);
            move_cursor(bx + 4, cy + 3);
            printf("%s?  ?  ?  ?  ?%s", CLR_DIM, CLR_RESET);
            } else {
        }
        }

        /* Nome, descrição e instrução à direita da preview */
        move_cursor(bx + 26, cy + 1);
        printf("%s◀%s  %s%-16s%s  %s▶%s",
               CLR_CYAN, CLR_RESET,
               CLR_TITLE, maps[m->map_selected], CLR_RESET,
               CLR_CYAN, CLR_RESET);
        move_cursor(bx + 26, cy + 3);
        printf("%s%s%s", CLR_SUBTITLE, descs[m->map_selected], CLR_RESET);
        move_cursor(bx + 26, cy + 5);
        printf("%s← → A D ou M para trocar%s", CLR_DIM, CLR_RESET);
    }

    /* Divisor antes do menu */
    cy += 7;
    if (!drawn) draw_divider(bx, cy, bw);

    /* ── Menu de opções ── */
    cy += 2;
    if (!drawn || m->menu_selected != last_sel) {
        last_sel = m->menu_selected;
        int mx = bx + 12;
        int item_w = 46;

        menu_item_styled(mx, cy + 0, m->menu_selected == 0,
                        "▶  S T A R T", "", item_w);

        menu_item_styled(mx, cy + 1, m->menu_selected == 1,
                        "◆  J O G O   A U T O M A T I C O", "", item_w);

        menu_item_styled(mx, cy + 2, m->menu_selected == 2,
                        "★  I N S T R U C O E S", "", item_w);

        menu_item_styled(mx, cy + 3, m->menu_selected == 3,
                        "▲  R A N K   J O G A D O R E S", "", item_w);

        menu_item_styled(mx, cy + 4, m->menu_selected == 4,
                        "■  S A I R", "", item_w);

    }
        cy += 7;

        {
            int blink = (m->frame_count / 12) % 2;

            if (!drawn || blink != last_blink) {
                last_blink = blink;

                move_cursor(bx + 4, cy);
                for (int i = 0; i < bw - 8; i++) printf(" ");

                if (blink == 0) {
                    const char *msg = "W S / ▲ ▼  navegar  ·  ENTER  selecionar  ·  A D / ◀ ▶  trocar mapa";
                    print_abs(bx + (bw - 68) / 2, cy, CLR_SUBTITLE, msg);
                }
            }
        }
    
    /* Rodapé arcade */
    {
        const char *foot = " INSERT COIN  ·  CREDITS 99  ·  © 2026 ";
        int flen = 38;
        move_cursor(bx + (bw - flen) / 2, by + bh - 3);
        printf("%s%s%s", CLR_DIM, foot, CLR_RESET);
    }

    view_flush();
    m->frame_count++;
    drawn = 1;
}

/* ======================== GAME OVER ======================== */

void view_draw_gameover(GameModel *m) {
    view_clear();
    
    int W = 70, H = 20;
    int cx = 2;
    int cy = OFFSET_Y + (MAP_H - H) / 2;

    draw_box_shadow(cx, cy, W, H);

    int tx = cx + 6;
    int ty = cy + 1;
    /* VITORIA — 48 cols visuais, pad=(70-48)/2=11 */
    print_abs(cx + 11, ty+0,  CLR_PACMAN,    "██  ██ ██████ ██████  ████  █████  ██████  ████ ");
    print_abs(cx + 11, ty+1,  CLR_PACMAN,    "██  ██   ██     ██   ██  ██ ██  ██   ██   ██  ██");
    print_abs(cx + 11, ty+2,  CLR_PACMAN,    " ████    ██     ██   ██  ██ █████    ██   ██████ ");
    print_abs(cx + 11, ty+3,  CLR_PACMAN,    "  ██   ██████   ██    ████  ██  ██ ██████ ██  ██ ");

    /* DOS — 20 cols visuais, pad=(70-20)/2=25 */
    print_abs(cx + 25, ty+5,  CLR_VULN,     "█████   ████   █████");
    print_abs(cx + 25, ty+6,  CLR_VULN,     "██  ██ ██  ██ ██__  ");
    print_abs(cx + 25, ty+7,  CLR_VULN,     "██  ██ ██  ██     ██ ");
    print_abs(cx + 25, ty+8,  CLR_VULN,     "█████   ████  █████ ");

    /* FANTASMAS — 63 cols visuais, pad=(70-63)/2=3 */
    print_abs(cx + 3,  ty+10, CLR_GAMEOVER, "██████  ████  ██  ██ ██████  ████   █████ ██   ██  ████   █████");
    print_abs(cx + 3,  ty+11, CLR_GAMEOVER, "██     ██  ██ ███ ██   ██   ██  ██ ██__   ███ ███ ██  ██ ██__  ");
    print_abs(cx + 3,  ty+12, CLR_GAMEOVER, "████   ██████ ██████   ██   ██████     ██ ███████ ██████     ██");
    print_abs(cx + 3,  ty+13, CLR_GAMEOVER, "██     ██  ██ ██  ██   ██   ██  ██ █████  ██   ██ ██  ██ █████ ");
    move_cursor(cx + 10, cy + H - 4);
    printf("%s SCORE FINAL %s  %s%s%8d%s  %s│%s  %s HI-SCORE %s  %s%s%8d%s",
           CLR_PANEL_HDR, CLR_RESET, CLR_SCORE, "\033[1m", m->score, CLR_RESET,
           CLR_DIM, CLR_RESET,
           CLR_PANEL_HDR, CLR_RESET, CLR_TITLE, "\033[1m", m->high_score, CLR_RESET);
    move_cursor(cx + 8, cy + H - 3);
    printf("%s│║ ▓  ║│%s  %sENTER%s menu  ·  %sH%s scores  ·  %sQ%s sair  %s│║ ▓  ║│%s",
           CLR_BLINKY, CLR_RESET, CLR_CYAN, CLR_DIM, CLR_CYAN, CLR_DIM, CLR_CYAN, CLR_DIM,
           CLR_BLINKY, CLR_RESET);

    view_flush();
}

/* ======================== VITORIA ======================== */

void view_draw_win(GameModel *m) {
    /* Flash dramático nas paredes */
    const char *flash_colors[] = {
        CLR_TITLE, CLR_TITLE_ALT, CLR_GREEN, CLR_CYAN, CLR_MAGENTA, CLR_TITLE
    };
    for (int f = 0; f < 12; f++) {
        const char *clr = flash_colors[f % 6];
        for (int y = 0; y < MAP_H; y++)
            for (int x = 0; x < MAP_W; x++)
                if (m->grid[y][x] == TILE_WALL) {
                    const char *g = wall_glyph(m, x, y);
                    move_cursor(OFFSET_X + x * CELL_W, OFFSET_Y + y);
                    printf("%s%s%s", clr, g, CLR_RESET);
                }
        view_flush();
        sleep_ms(120);
    }
    view_clear();

    int W = 56, H = 18;
    int cx = 4;
    int cy = 3;
    draw_box_shadow(cx, cy, W, H);

    print_abs(cx + 19, cy + 2, CLR_WIN_CLR, "★  FOME SACIADA  ★");

    move_cursor(cx + 10, cy + 4);
    printf("%sSCORE FINAL%s   %s%d%s    %sNIVEL%s   %s%d%s",
           CLR_DIM, CLR_RESET, CLR_TITLE, m->score, CLR_RESET,
           CLR_DIM, CLR_RESET, CLR_CYAN, m->level, CLR_RESET);

    /* Benchmark de sorting */
    move_cursor(cx + 14, cy + 6);
    printf("%sBENCHMARK DE ORDENAÇÃO  (μs)%s", CLR_GREEN, CLR_RESET);

    const char *sort_names[7] = {"Bubble","Selection","Insertion","Shell","Merge","Quick","Heap"};

    long long max_t = 1;
    for (int i = 0; i < 7; i++)
        if (m->sort_times[i] > max_t) max_t = m->sort_times[i];

    for (int i = 0; i < 7; i++) {
        int rr = cy + 7 + i;
        move_cursor(cx + 4, rr);
        printf("%s%-10s%s ", CLR_CYAN, sort_names[i], CLR_RESET);

        int bw = 26;
        int filled = (int)((m->sort_times[i] * bw) / max_t);
        if (filled < 1 && m->sort_times[i] > 0) filled = 1;
        if (filled > bw) filled = bw;
        printf("%s", CLR_TITLE_ALT);
        for (int j = 0; j < filled; j++)       printf("█");
        printf("%s", CLR_DIM2);
        for (int j = filled; j < bw; j++)      printf("░");
        printf("%s  %s%6lld%s μs",
               CLR_RESET, CLR_SCORE, m->sort_times[i], CLR_RESET);
    }

    move_cursor(cx + 13, cy + H - 2);
    printf("%sPressione ENTER para continuar%s", CLR_DIM, CLR_RESET);

    view_flush();
}

/* ======================== HIGH SCORES (com pódio) ======================== */

void view_draw_scores(GameModel *m) {
    view_clear();

    int W = 64, H = 34;
    int cx = 6, cy = 1;
    draw_box_shadow(cx, cy, W, H);

    print_abs(cx + 22, cy + 2, CLR_TITLE, "★  RANK JOGADORES  ★");
    print_abs(cx + 17, cy + 3, CLR_DIM,   "BST + Quick Sort em tempo real");

    int scores[20];
    char names[20][16];
    int count = 0;
    bst_inorder_rev(m->score_tree, scores, names, &count, 10);

    int sorted[20];
    memcpy(sorted, scores, count * sizeof(int));
    if (count > 1) quick_sort(sorted, 0, count - 1);

    /* ── Pódio para top 3 ── */
    int podium_y = cy + 5;
    int col2 = cx + 16;
    int col1 = cx + 27;
    int col3 = cx + 40;

    if (count >= 2) {
        char buf[48];
        { int nlen = strlen(names[1]); int pad = (9 - nlen) / 2;
        snprintf(buf, sizeof(buf), "%*s%s%*s", pad, "", names[1], 9-nlen-pad, "");
        print_abs(col2, podium_y,     CLR_SUBTITLE, buf); }
        { char sc[16]; snprintf(sc, sizeof(sc), "%d", scores[1]);
        int slen = strlen(sc); int pad = (9 - slen) / 2;
        snprintf(buf, sizeof(buf), "%*s%s%*s", pad, "", sc, 9-slen-pad, "");
        print_abs(col2, podium_y + 1, CLR_CYAN, buf); }
    }
    if (count >= 1) {
        char buf[48];
        { int nlen = strlen(names[0]) + 4; int pad = (11 - nlen) / 2;
        snprintf(buf, sizeof(buf), "%*s★ %s ★%*s", pad, "", names[0], 11-nlen-pad, "");
        print_abs(col1, podium_y - 1, CLR_TITLE, buf); }
        { char sc[16]; snprintf(sc, sizeof(sc), "%d", scores[0]);
        int slen = strlen(sc); int pad = (11 - slen) / 2;
        snprintf(buf, sizeof(buf), "%*s%s%*s", pad, "", sc, 11-slen-pad, "");
        print_abs(col1, podium_y,     CLR_TITLE, buf); }
    }
    if (count >= 3) {
        char buf[48];
        { int nlen = strlen(names[2]); int pad = (9 - nlen) / 2;
        snprintf(buf, sizeof(buf), "%*s%s%*s", pad, "", names[2], 9-nlen-pad, "");
        print_abs(col3, podium_y + 2, CLR_SUBTITLE, buf); }
        { char sc[16]; snprintf(sc, sizeof(sc), "%d", scores[2]);
        int slen = strlen(sc); int pad = (9 - slen) / 2;
        snprintf(buf, sizeof(buf), "%*s%s%*s", pad, "", sc, 9-slen-pad, "");
        print_abs(col3, podium_y + 3, CLR_ORANGE, buf); }
    }

    /* Blocos do pódio */
    if (count >= 2) {
        print_abs(col2, podium_y + 2, CLR_CYAN, " ┌─────┐ ");
        print_abs(col2, podium_y + 3, CLR_CYAN, " │  2  │ ");
        print_abs(col2, podium_y + 4, CLR_CYAN, " │     │ ");
        print_abs(col2, podium_y + 5, CLR_CYAN, " └─────┘ ");
    }
    if (count >= 1) {
        print_abs(col1, podium_y + 1, CLR_TITLE, "  ┌─────┐  ");
        print_abs(col1, podium_y + 2, CLR_TITLE, "  │  1  │  ");
        print_abs(col1, podium_y + 3, CLR_TITLE, "  │     │  ");
        print_abs(col1, podium_y + 4, CLR_TITLE, "  │     │  ");
        print_abs(col1, podium_y + 5, CLR_TITLE, "  └─────┘  ");
    }
    if (count >= 3) {
        print_abs(col3, podium_y + 3, CLR_ORANGE, " ┌─────┐ ");
        print_abs(col3, podium_y + 4, CLR_ORANGE, " │  3  │ ");
        print_abs(col3, podium_y + 5, CLR_ORANGE, " └─────┘ ");
    }

    /* ── Tabela 4-10 ── */
    int ty = cy + 15;
    move_cursor(cx + 9, ty);
    printf("%sPOS   NOME           PONTOS         GRADE%s", CLR_DIM, CLR_RESET);
    move_cursor(cx + 9, ty + 1);
    printf("%s─────────────────────────────────────────%s", CLR_DIM2, CLR_RESET);

    const char *grades[] = {"S+","S","A+","A","B+","B","C+","C","D","F"};
    const char *gclr[] = {
        CLR_TITLE, CLR_TITLE, CLR_GREEN, CLR_GREEN,
        CLR_CYAN, CLR_CYAN, CLR_MAGENTA, CLR_MAGENTA,
        CLR_ORANGE, CLR_GAMEOVER
    };

    for (int i = 3; i < 10; i++) {
        move_cursor(cx + 9, ty + 2 + (i - 3));
        if (i < count) {
            printf("  %s%2d.%s   %s%-10s%s   %s%7d%s pts    %s%2s%s",
                   CLR_DIM, i + 1, CLR_RESET,
                   CLR_SUBTITLE, names[i], CLR_RESET,
                   CLR_SCORE, scores[i], CLR_RESET,
                   gclr[i], grades[i], CLR_RESET);
        } else {
            printf("  %s%2d.   ---           -------         -%s",
                   CLR_DIM2, i + 1, CLR_RESET);
        }
    }

    /* Info estruturas */
    move_cursor(cx + 4, cy + H - 5);
    printf("%sBST%s h=%-2d n=%-2d   %sAVL%s h=%-2d b=%-2d   %sSort%s QuickSort O(n log n)",
           CLR_CYAN, CLR_RESET,
           bst_height(m->score_tree), bst_count(m->score_tree),
           CLR_CYAN, CLR_RESET,
           avl_height(m->powerup_tree), avl_balance_factor(m->powerup_tree),
           CLR_CYAN, CLR_RESET);

    move_cursor(cx + 20, cy + H - 3);
    printf("%sENTER para voltar ao menu%s", CLR_DIM, CLR_RESET);

    view_flush();
}

/* ======================== MODO EXPLICAÇÃO ======================== */

void view_draw_help(GameModel *m) {
    (void)m;
    view_clear();

    int W = 68, H = 34;
    int bx = 4, by = 2;
    draw_box_shadow(bx, by, W, H);

    print_abs(bx + 10, by + 2, CLR_TITLE, "★  M O D O   D E B U G:   A R C   G H O S T  ★");
    print_abs(bx + 18, by + 3, CLR_DIM,   "Como vencer e a logica do sistema");

    int r = by + 5;

    move_cursor(bx + 3, r++); printf("%s● MISSÃO ARC%s", CLR_GREEN, CLR_RESET);
    move_cursor(bx + 5, r++); printf("%sColete todos os pontos do labirinto sem sofrer game over.%s", CLR_SUBTITLE, CLR_RESET);
    move_cursor(bx + 5, r++); printf("%sZerou os pontos → próximo nível.%s", CLR_SUBTITLE, CLR_RESET);
    r++;

    move_cursor(bx + 3, r++); printf("%s● FOME DE GHOST  %s ●  %s(50 pts)%s",
                                     CLR_GREEN, CLR_POWER, CLR_DIM, CLR_RESET);
    move_cursor(bx + 5, r++); printf("%sO power-up inverte o sistema. Ghosts vulneraveis rendem:%s", CLR_SUBTITLE, CLR_RESET);
    move_cursor(bx + 5, r++); printf("  %s200 → 400 → 800 → 1600 pts%s (combo dobra a cada um)",
                                     CLR_ORANGE, CLR_RESET);
    r++;

    move_cursor(bx + 3, r++); printf("%s● I.A. DOS GHOSTS%s", CLR_GREEN, CLR_RESET);
    move_cursor(bx + 5, r++); printf("%sᗣ%s %sBlinky%s azul: %sDijkstra%s (calcula a rota mínima)",
                                     CLR_BLINKY, CLR_RESET, CLR_BLINKY, CLR_RESET, CLR_CYAN, CLR_RESET);
    move_cursor(bx + 5, r++); printf("%sᗣ%s %sPinky%s  rosa:     %sBFS%s (busca em largura, antecipa o Pac)",
                                     CLR_PINKY, CLR_RESET, CLR_PINKY, CLR_RESET, CLR_CYAN, CLR_RESET);
    move_cursor(bx + 5, r++); printf("%sᗣ%s %sInky%s   ciano:    %sDFS%s (profundidade, comportamento caótico)",
                                     CLR_INKY, CLR_RESET, CLR_INKY, CLR_RESET, CLR_CYAN, CLR_RESET);
    move_cursor(bx + 5, r++); printf("%sᗣ%s %sClyde%s  laranja:  %sManhattan%s (distância direta e simples)",
                                     CLR_CLYDE, CLR_RESET, CLR_CLYDE, CLR_RESET, CLR_CYAN, CLR_RESET);
    r++;

    move_cursor(bx + 3, r++); printf("%s● CONTROLES%s", CLR_GREEN, CLR_RESET);
    move_cursor(bx + 5, r++); printf("%sW A S D%s ou %s← ↑ ↓ →%s   mover Pac",
                                     CLR_CYAN, CLR_RESET, CLR_CYAN, CLR_RESET);
    move_cursor(bx + 5, r++); printf("%sP%s pausa    %sQ%s sair    %sH%s scores",
                                     CLR_CYAN, CLR_RESET, CLR_CYAN, CLR_RESET, CLR_CYAN, CLR_RESET);
    r++;

    move_cursor(bx + 3, r++); printf("%s● AUTO-PLAY%s", CLR_GREEN, CLR_RESET);
    move_cursor(bx + 5, r++); printf("%sUsa Simulated Annealing planejando passos futuros.%s",
                                     CLR_SUBTITLE, CLR_RESET);
    move_cursor(bx + 5, r++); printf("%sCom power-up, ativa modo HUNT p/ Ghosts vulneraveis.%s",
                                     CLR_SUBTITLE, CLR_RESET);

    move_cursor(bx + 20, by + H - 3);
    printf("%sENTER / Esc — voltar ao menu%s", CLR_DIM, CLR_RESET);

    view_flush();
}
