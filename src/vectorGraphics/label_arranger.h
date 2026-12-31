// label_arranger.h
// 
// -------------------------------------------------
// Copyright 2015-2027 Dominic Ford
//
// This file is part of StarCharter.
//
// StarCharter is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// StarCharter is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with StarCharter.  If not, see <https://www.gnu.org/licenses/>.
// -------------------------------------------------

#ifndef LABEL_ARRANGER_H
#define LABEL_ARRANGER_H 1

#include "settings/chart_config.h"
#include "vectorGraphics/cairo_page.h"

//! The maximum number of possible label positions around a point-like object that <chart_label_point_positions> may
//! return: eight close to the object, up to <MAX_POINT_LABEL_GAP_POSITIONS> between the lines leaving it, and eight
//! further out
#define MAX_POINT_LABEL_GAP_POSITIONS 8
#define MAX_POINT_LABEL_POSITIONS (16 + MAX_POINT_LABEL_GAP_POSITIONS)

//! The largest cost of minor overlaps (see <chart_label_buffer_allow_minor_collisions>) that the labels next to stars
//! and deep sky objects accept, so that they stay close to the objects they label. This allows a label to cross a
//! line, or to cover a faint star, but not to cover a bright star or another label.
#define POINT_LABEL_MINOR_COLLISION_LIMIT 0.5

char *string_malloc_copy(const char *in);

int chart_label_point_positions(label_position *possible_positions, const cairo_page *p, const chart_config *s,
                                double x, double y, double offset);

void chart_label_buffer(cairo_page *p, chart_config *s, colour colour, const char *label,
                        const label_position *possible_positions, int possible_position_count, int multiple_labels,
                        int make_background, double font_size, int font_bold, int font_italic, double extra_margin,
                        double priority, int must_display, int add_to_collision_map);

void chart_label_buffer_tolerate_collisions(cairo_page *p, double tolerated_collision_cost);

void chart_label_buffer_allow_minor_collisions(cairo_page *p, double minor_collision_limit);

void chart_label_unbuffer(cairo_page *p);

void chart_add_label_exclusion(cairo_page *p, const chart_config *s, double x_min, double x_max, double y_min,
                               double y_max);

void chart_add_label_exclusion_weighted(cairo_page *p, const chart_config *s, double x_min, double x_max,
                                        double y_min, double y_max, double weight);

void chart_add_label_exclusion_line(cairo_page *p, double x0, double y0, double x1, double y1, double weight);

int chart_check_label_exclusion(const cairo_page *p, double x_min, double x_max, double y_min, double y_max);

int chart_label(cairo_page *p, chart_config *s, colour colour, const char *label,
                const label_position *possible_positions, int possible_position_count, int multiple_labels,
                int make_background, double font_size, int font_bold, int font_italic,
                double extra_margin, int must_display, double tolerated_collision_cost, double minor_collision_limit,
                int add_to_collision_map,
                const double *position_blocking);

#endif
