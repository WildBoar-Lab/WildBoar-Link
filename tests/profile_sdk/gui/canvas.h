#pragma once
#include <stddef.h>
typedef struct Canvas Canvas;
typedef enum { FontPrimary, FontSecondary } Font;
typedef enum { ColorBlack, ColorWhite } Color;
void canvas_clear(Canvas*);
void canvas_set_font(Canvas*, Font);
void canvas_set_color(Canvas*, Color);
void canvas_draw_str(Canvas*, int, int, const char*);
void canvas_draw_box(Canvas*, int, int, size_t, size_t);
size_t canvas_string_width(Canvas*, const char*);
