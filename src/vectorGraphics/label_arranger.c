// label_arranger.c
// 
// -------------------------------------------------
// Copyright 2015-2026 Dominic Ford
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
// along with StarCharter.  If not, see <http://www.gnu.org/licenses/>.
// -------------------------------------------------

#include <stdlib.h>
#include <string.h>
#include <math.h>

#include <cairo/cairo.h>
#include <cairo/cairo-ps.h>

#include <gsl/gsl_math.h>

#include "coreUtils/errorReport.h"
#include "listTools/ltMemory.h"
#include "settings/chart_config.h"
#include "vectorGraphics/cairo_page.h"
#include "vectorGraphics/label_arranger.h"

//! string_make_permanent - Copy a string into a new malloced buffer
//! \param [in] in - The input string to copy
//! \return - A pointer to a new malloced buffer containing a copy of the input string

char *string_make_permanent(const char *in) {
    if (in == NULL) return NULL;
    const int len = (int) strlen(in);
    char *out = lt_malloc(len + 2);
    strcpy(out, in);
    return out;
}

//! point_label_position_append - Append a label position to a list of possible positions for a point-like object.
//! Stops with a fatal error, without writing, if the list already holds <MAX_POINT_LABEL_POSITIONS> entries.
//! \param [in|out] possible_positions - Array of possible label positions to append to
//! \param [in|out] n - The number of label positions already in <possible_positions>; incremented
//! \param [in] position - The label position to append

static void point_label_position_append(label_position *possible_positions, int *n, const label_position position) {
    // Check for buffer overrun before writing
    if (*n >= MAX_POINT_LABEL_POSITIONS) {
        stch_fatal(__FILE__, __LINE__, "Exceeded maximum number of point label positions");
        exit(1);
    }
    possible_positions[(*n)++] = position;
}

//! chart_label_point_positions - Populate a list of the possible positions for a text label next to a point-like
//! object, such as a star or planet. In order of preference, these are: to the right, to the left, below and above
//! the object, followed by the four diagonal directions.
//! \param [out] possible_positions - Array to populate with possible label positions. Must have space for at least
//! <MAX_POINT_LABEL_POSITIONS> entries.
//! \param [in] x - The x position of the object (tangent plane angular coordinates)
//! \param [in] y - The y position of the object (tangent plane angular coordinates)
//! \param [in] offset - The distance of the label from the centre of the object (Cairo pixels)
//! \return - The number of label positions written to <possible_positions>; at most <MAX_POINT_LABEL_POSITIONS>

int chart_label_point_positions(label_position *possible_positions, const double x, const double y,
                                const double offset) {
    // The offset along each axis of the diagonal positions, so they are the same distance from the object
    const double d = offset / M_SQRT2;
    int n = 0;

    point_label_position_append(possible_positions, &n, (label_position){x, y, 0, offset, 0, -1, 0});
    point_label_position_append(possible_positions, &n, (label_position){x, y, 0, -offset, 0, 1, 0});
    point_label_position_append(possible_positions, &n, (label_position){x, y, 0, 0, offset, 0, -1});
    point_label_position_append(possible_positions, &n, (label_position){x, y, 0, 0, -offset, 0, 1});
    point_label_position_append(possible_positions, &n, (label_position){x, y, 0, d, -d, -1, 1});
    point_label_position_append(possible_positions, &n, (label_position){x, y, 0, d, d, -1, -1});
    point_label_position_append(possible_positions, &n, (label_position){x, y, 0, -d, -d, 1, 1});
    point_label_position_append(possible_positions, &n, (label_position){x, y, 0, -d, d, 1, -1});
    return n;
}

//! chart_label_buffer - Schedule a label to be rendered onto the star chart next time we call <chart_label_unbuffer>.
//! \param [in|out] p - A structure describing the status of the drawing surface
//! \param [in] s - Settings for the star chart we are drawing
//! \param [in] colour - The colour to use to write the text
//! \param [in] label - The string of the text label
//! \param [in] possible_positions - A list of possible positions for this label, in order of preference (star chart
//! angular coordinates)
//! \param [in] possible_position_count - The number of positions in <possible_positions>
//! \param [in] multiple_labels - Boolean flag indicating whether this object has multiple labels around it
//! \param [in] make_background - Make a background behind this label
//! \param [in] font_size - Font size of label
//! \param [in] font_bold - Boolean indicating whether to render label in bold
//! \param [in] font_italic - Boolean indicating whether to render label in italic
//! \param [in] extra_margin - Expand the margin around this label by the given numerical factor
//! \param [in] priority - The priority of this label. Labels are rendered in order of ascending priority, so labels
//! with lower values are placed first.
//! \param [in] must_display - Boolean indicating that this label must be displayed, even if it collides with other
//! labels or goes off the edge of the plot. Such labels are rendered before all other labels.
//! \param [in] add_to_collision_map - Boolean indicating whether to add this label to the collision map, so that
//! labels rendered later avoid it

void chart_label_buffer(cairo_page *p, chart_config *s, const colour colour, const char *label,
                        const label_position *possible_positions, const int possible_position_count,
                        const int multiple_labels, const int make_background, const double font_size,
                        const int font_bold, const int font_italic, const double extra_margin, const double priority,
                        const int must_display, const int add_to_collision_map) {
    // Check for buffer overrun before writing
    if (p->labels_buffer_counter >= MAX_LABELS) {
        stch_fatal(__FILE__, __LINE__, "Exceeded maximum number of text labels");
        exit(1);
    }

    p->labels_buffer[p->labels_buffer_counter].s = s;
    p->labels_buffer[p->labels_buffer_counter].colour = colour;
    p->labels_buffer[p->labels_buffer_counter].label = string_make_permanent(label);

    // Copy list of possible positions
    p->labels_buffer[p->labels_buffer_counter].possible_position_count = possible_position_count;

    p->labels_buffer[p->labels_buffer_counter].possible_positions = lt_malloc(
        possible_position_count * sizeof(label_position)
    );
    memcpy(p->labels_buffer[p->labels_buffer_counter].possible_positions,
           possible_positions,
           possible_position_count * sizeof(label_position)
    );

    p->labels_buffer[p->labels_buffer_counter].multiple_labels = multiple_labels;
    p->labels_buffer[p->labels_buffer_counter].make_background = make_background;
    p->labels_buffer[p->labels_buffer_counter].font_size = font_size;
    p->labels_buffer[p->labels_buffer_counter].font_bold = font_bold;
    p->labels_buffer[p->labels_buffer_counter].font_italic = font_italic;
    p->labels_buffer[p->labels_buffer_counter].extra_margin = extra_margin;
    p->labels_buffer[p->labels_buffer_counter].priority = priority;
    p->labels_buffer[p->labels_buffer_counter].must_display = must_display;
    p->labels_buffer[p->labels_buffer_counter].add_to_collision_map = add_to_collision_map;
    p->labels_buffer[p->labels_buffer_counter].buffer_index = p->labels_buffer_counter;
    p->labels_buffer_counter++;
}

//! chart_label_sorter - Sort all of the text labels which have been buffered via calls to <chart_label_buffer> into
//! order: labels which must be displayed come first, and then all labels are sorted by ascending priority. Labels
//! with equal priority are kept in the order they were buffered, so that the sort is deterministic.
//! \param [in] a_void - First label to compare
//! \param [in] b_void - Second label to compare
//! \return - Comparison of the priority of the two labels

int chart_label_sorter(const void *a_void, const void *b_void) {
    const label_buffer_item *a = a_void;
    const label_buffer_item *b = b_void;
    if (a->must_display && !b->must_display) return -1;
    if (b->must_display && !a->must_display) return 1;
    if (a->priority > b->priority) return 1;
    if (a->priority < b->priority) return -1;
    if (a->buffer_index > b->buffer_index) return 1;
    if (a->buffer_index < b->buffer_index) return -1;
    return 0;
}

//! chart_add_label_exclusion - Add an exclusion region where text labels should not be placed.
//! \param [in|out] p - A structure describing the status of the drawing surface
//! \param [in] s - Settings for the star chart we are drawing
//! \param [in] x_min - The left extent of the exclusion rectangle
//! \param [in] x_max - The right extent of the exclusion rectangle
//! \param [in] y_min - The top extent of the exclusion rectangle
//! \param [in] y_max - The bottom extent of the exclusion rectangle

void chart_add_label_exclusion(cairo_page *p, const chart_config *s, const double x_min, const double x_max,
                               const double y_min, const double y_max) {
    p->exclusion_regions[p->exclusion_region_counter].x_min = x_min;
    p->exclusion_regions[p->exclusion_region_counter].x_max = x_max;
    p->exclusion_regions[p->exclusion_region_counter].y_min = y_min;
    p->exclusion_regions[p->exclusion_region_counter].y_max = y_max;

    // Debugging code to draw bounding box around text item
    if (0) {
        cairo_set_source_rgb(s->cairo_draw, 1, 0, 0);
        double a, b, c, d;
        fetch_canvas_coordinates(&a, &b, x_min, y_min, s);
        fetch_canvas_coordinates(&c, &d, x_max, y_max, s);
        cairo_move_to(s->cairo_draw, a - 1, b - 1);
        cairo_line_to(s->cairo_draw, a - 1, d + 1);
        cairo_line_to(s->cairo_draw, c + 1, d + 1);
        cairo_line_to(s->cairo_draw, c + 1, b - 1);
        cairo_close_path(s->cairo_draw);
        cairo_stroke(s->cairo_draw);
    }

    p->exclusion_region_counter++;

    // Check for buffer overrun
    if (p->exclusion_region_counter >= MAX_EXCLUSION_REGIONS) {
        stch_fatal(__FILE__, __LINE__, "Exceeded maximum label exclusion regions");
    }
}

//! chart_add_label_exclusion_line - Add a line segment drawn on the chart to the list of features that text labels
//! must not overlap
//! \param [in|out] p - A structure describing the status of the drawing surface
//! \param [in] x0 - The x coordinate of the start of the line segment (star chart angular coordinates)
//! \param [in] y0 - The y coordinate of the start of the line segment (star chart angular coordinates)
//! \param [in] x1 - The x coordinate of the end of the line segment (star chart angular coordinates)
//! \param [in] y1 - The y coordinate of the end of the line segment (star chart angular coordinates)

void chart_add_label_exclusion_line(cairo_page *p, const double x0, const double y0,
                                    const double x1, const double y1) {
    p->exclusion_lines[p->exclusion_line_counter].x0 = x0;
    p->exclusion_lines[p->exclusion_line_counter].y0 = y0;
    p->exclusion_lines[p->exclusion_line_counter].x1 = x1;
    p->exclusion_lines[p->exclusion_line_counter].y1 = y1;
    p->exclusion_line_counter++;

    // Check for buffer overrun
    if (p->exclusion_line_counter >= MAX_EXCLUSION_LINES) {
        stch_fatal(__FILE__, __LINE__, "Exceeded maximum label exclusion lines");
    }
}

//! line_intersects_rectangle - Test whether a line segment passes through any part of a rectangle, using the
//! Liang-Barsky line clipping algorithm
//! \param [in] l - The line segment
//! \param [in] x_min - The left edge of the rectangle
//! \param [in] x_max - The right edge of the rectangle
//! \param [in] y_min - The top edge of the rectangle
//! \param [in] y_max - The bottom edge of the rectangle
//! \return - Boolean indicating whether the line segment passes through the rectangle

static int line_intersects_rectangle(const exclusion_line *l, const double x_min, const double x_max,
                                     const double y_min, const double y_max) {
    const double dx = l->x1 - l->x0;
    const double dy = l->y1 - l->y0;

    // For each edge of the rectangle, <q> is the distance of the start of the line inside that edge, and <p> is the
    // rate at which the line moves outwards across it
    const double p[4] = {-dx, dx, -dy, dy};
    const double q[4] = {l->x0 - x_min, x_max - l->x0, l->y0 - y_min, y_max - l->y0};

    // The range of the parameter t along the line (0 at the start; 1 at the end) which lies inside the rectangle
    double t0 = 0, t1 = 1;

    for (int i = 0; i < 4; i++) {
        if (p[i] == 0) {
            // Line runs parallel to this edge; reject it if it lies outside
            if (q[i] < 0) return 0;
        } else {
            const double t = q[i] / p[i];
            if (p[i] < 0) {
                if (t > t1) return 0;
                if (t > t0) t0 = t;
            } else {
                if (t < t0) return 0;
                if (t < t1) t1 = t;
            }
        }
    }
    return 1;
}

//! chart_check_label_exclusion - Check whether a new label collides with anything in the label collision map: the
//! exclusion regions (labels already rendered, and objects such as stars) and the lines that labels must avoid
//! \param [in] p - A structure describing the status of the drawing surface
//! \param [in] x_min - The left edge of the new label
//! \param [in] x_max - The right edge of the new label
//! \param [in] y_min - The top edge of the new label
//! \param [in] y_max - The bottom edge of the new label
//! \return - Boolean indicating whether this label collides with anything in the collision map

int chart_check_label_exclusion(const cairo_page *p, const double x_min, const double x_max, const double y_min,
                                const double y_max) {
    // Do not allow label positions which collide with ones we've already rendered
    int collision = 0;
    for (int i = 0; i < p->exclusion_region_counter; i++) {
        if (
            (x_max > p->exclusion_regions[i].x_min) &&
            (x_min < p->exclusion_regions[i].x_max) &&
            (y_max > p->exclusion_regions[i].y_min) &&
            (y_min < p->exclusion_regions[i].y_max)
        ) {
            collision = 1;
            break;
        }
    }

    // Do not allow label positions which overlap lines which labels must avoid
    for (int i = 0; (i < p->exclusion_line_counter) && (!collision); i++) {
        if (line_intersects_rectangle(&p->exclusion_lines[i], x_min, x_max, y_min, y_max)) {
            collision = 1;
        }
    }
    return collision;
}

//! label_placement - The geometry of a text label placed at one of its possible positions
typedef struct label_placement {
    //! The point on the canvas about which the label is rotated (Cairo pixels)
    double x_canvas_pivot, y_canvas_pivot;

    //! The offset of the text from the pivot point, to achieve the requested alignment (Cairo pixels)
    double x_alignment_offset, y_alignment_offset;

    //! Bounding box of the label, including its margin (star chart angular coordinates)
    double x_min, x_max, y_min, y_max;

    //! Rotation of the label (degrees)
    double rotation;
} label_placement;

//! chart_label_placement - Work out where a text label would be drawn if placed at a given position, and the
//! bounding box it would occupy. The font must already have been selected.
//! \param [in] s - Settings for the star chart we are drawing
//! \param [in] label - The string of the text label
//! \param [in] pos - The position at which to place the label
//! \param [in] multiple_labels - Boolean flag indicating whether this object has multiple labels around it
//! \param [in] extra_margin - Expand the margin around this label by the given numerical factor
//! \param [out] out - The geometry of the label at this position
//! \return - Zero on success. One if this position is not finite, and so cannot be used.

static int chart_label_placement(const chart_config *s, const char *label, const label_position pos,
                                 const int multiple_labels, const double extra_margin, label_placement *out) {
    // Reject this position if it is not finite
    if (
        (!gsl_finite(pos.x)) || (!gsl_finite(pos.y)) || (!gsl_finite(pos.rotation)) ||
        (!gsl_finite(pos.offset_x)) || (!gsl_finite(pos.offset_y))
    ) {
        return 1;
    }

    // Measure text bounding box
    cairo_text_extents_t extents;
    cairo_text_extents(s->cairo_draw, label, &extents);

    out->rotation = pos.rotation;
    fetch_canvas_coordinates(&out->x_canvas_pivot, &out->y_canvas_pivot, pos.x, pos.y, s);

    // Apply user-requested text offset
    out->x_canvas_pivot += pos.offset_x;
    out->y_canvas_pivot += pos.offset_y;

    // Work out offset to achieve requested text alignment
    out->x_alignment_offset = 0;
    out->y_alignment_offset = 0;

    switch (pos.h_align) {
        case 1:
            out->x_alignment_offset -= extents.width + extents.x_bearing; // right align
            break;
        case 0:
            out->x_alignment_offset -= extents.width / 2 + extents.x_bearing; // centre align
            break;
        case -1:
            out->x_alignment_offset -= extents.x_bearing; // left align
            break;
        default:
            break;
    }

    switch (pos.v_align) {
        case 1:
            out->y_alignment_offset -= extents.height + extents.y_bearing; // top align
            break;
        case 0:
            out->y_alignment_offset -= extents.height / 2 + extents.y_bearing; // centre align
            break;
        case -1:
            out->y_alignment_offset -= extents.y_bearing; // bottom align
            break;
        default:
            break;
    }

    // Work out final canvas position, neglecting text rotation
    const double x_canvas = out->x_canvas_pivot + out->x_alignment_offset;
    const double y_canvas = out->y_canvas_pivot + out->y_alignment_offset;

    // Calculate approximate bounding box for this label
    const double margin = multiple_labels ? 0.01 : 0.07;
    double x_min, x_max, y_min, y_max;
    fetch_graph_coordinates(x_canvas, y_canvas, &x_min, &y_min, s);
    fetch_graph_coordinates(x_canvas + extents.width, y_canvas - extents.height, &x_max, &y_max, s);

    // Check that limits are the right way around
    if (x_max < x_min) {
        const double tmp = x_max;
        x_max = x_min;
        x_min = tmp;
    }
    if (y_max < y_min) {
        const double tmp = y_max;
        y_max = y_min;
        y_min = tmp;
    }

    // Work out how much space to allow around this label
    const double x_margin = margin * (x_max - x_min) * (extra_margin + 1.);
    const double y_margin = margin * (y_max - y_min) * 2.3 * (extra_margin + 1.);

    // Enlarge bounding box by margin
    out->x_min = x_min - x_margin;
    out->x_max = x_max + x_margin;
    out->y_min = y_min - y_margin;
    out->y_max = y_max + y_margin;
    return 0;
}

//! chart_label_select_font - Select the font in which a text label is to be written
//! \param [in] s - Settings for the star chart we are drawing
//! \param [in] font_size - Font size of label
//! \param [in] font_bold - Boolean indicating whether to render label in bold
//! \param [in] font_italic - Boolean indicating whether to render label in italic

static void chart_label_select_font(const chart_config *s, const double font_size, const int font_bold,
                                    const int font_italic) {
    cairo_set_font_size(s->cairo_draw, 2 * s->mm * font_size * s->font_size);
    cairo_select_font_face(s->cairo_draw, s->font_family,
                           font_italic ? CAIRO_FONT_SLANT_ITALIC : CAIRO_FONT_SLANT_NORMAL,
                           font_bold ? CAIRO_FONT_WEIGHT_BOLD : CAIRO_FONT_WEIGHT_NORMAL);
}

//! chart_label - Write a text label onto a cairo page immediately. If scores are supplied for how much each possible
//! position would obstruct the labels still to be placed, the least obstructive acceptable position is chosen.
//! \param [in|out] p - A structure describing the status of the drawing surface
//! \param [in] s - Settings for the star chart we are drawing
//! \param [in] colour - The colour to use to write the text
//! \param [in] label - The string of the text label
//! \param [in] possible_positions - A list of possible positions for this label, in order of preference (star chart
//! angular coordinates)
//! \param [in] possible_position_count - The number of positions in <possible_positions>
//! \param [in] multiple_labels - Boolean flag indicating whether this object has multiple labels around it
//! \param [in] make_background - Make a background behind this label
//! \param [in] font_size - Font size of label
//! \param [in] font_bold - Boolean indicating whether to render label in bold
//! \param [in] font_italic - Boolean indicating whether to render label in italic
//! \param [in] extra_margin - Expand the margin around this label by the given numerical factor
//! \param [in] must_display - Boolean indicating that this label must be displayed, even if it collides with other
//! labels or goes off the edge of the plot. A position which avoids both of these is still used if one is available.
//! \param [in] add_to_collision_map - Boolean indicating whether to add this label to the collision map, so that
//! labels rendered later avoid it
//! \param [in] position_blocking - For each entry in <possible_positions>, a score for how much placing the label
//! there would obstruct the labels still to be placed. Among acceptable positions, the one with the lowest score is
//! chosen, with ties going to the earliest. Each position's own <penalty> is added to its score. If NULL, the scores
//! are just the penalties.
//! \return - Zero on success. One if no acceptable position was found, in which case the label is not drawn.

int chart_label(cairo_page *p, chart_config *s, const colour colour, const char *label,
                const label_position *possible_positions, const int possible_position_count, const int multiple_labels,
                const int make_background, const double font_size, const int font_bold, const int font_italic,
                const double extra_margin, const int must_display, const int add_to_collision_map,
                const double *position_blocking) {
    // Select font
    chart_label_select_font(s, font_size, font_bold, font_italic);

    // Search the possible positions in up to three passes, relaxing the constraints on each pass:
    // pass 0 - the label must lie within the plot, and must not collide with any previous label;
    // pass 1 - the label must not collide with any previous label, but may go outside the edges of the plot;
    // pass 2 - any position is accepted.
    // Labels which are not required to be displayed are only placed in pass 0.
    const int pass_count = must_display ? 3 : 1;
    label_placement placement = {0};
    int found = 0;
    double best_score = 0;

    for (int pass = 0; (pass < pass_count) && (!found); pass++) {
        // Loop over all the possible positions for this label, trying each in turn
        for (int position_count = 0; position_count < possible_position_count; position_count++) {
            const label_position pos = possible_positions[position_count];
            // Score this position by its penalty, plus how much it would obstruct the labels still to be placed
            const double score = pos.penalty +
                                 ((position_blocking != NULL) ? position_blocking[position_count] : 0);

            // Skip positions which score no better than the best acceptable one found so far
            if (found && (score >= best_score)) continue;

            // Work out where the label would go at this position, rejecting positions which are not finite
            label_placement candidate;
            if (chart_label_placement(s, label, pos, multiple_labels, extra_margin, &candidate) != 0) continue;

            // Do not allow label positions which go outside edges of the plot
            if ((pass < 1) && (
                (candidate.x_min < s->x_min) || (candidate.x_max > s->x_max) ||
                (candidate.y_min < s->y_min) || (candidate.y_max > s->y_max))) {
                continue;
            }

            // Reject label if it collides with one we've already rendered
            // We do collision detection without applying rotation, to keep things simple
            if ((pass < 2) && chart_check_label_exclusion(p, candidate.x_min, candidate.x_max,
                                                          candidate.y_min, candidate.y_max)) {
                continue;
            }

            // Label position is acceptable, and is the best scoring found so far
            placement = candidate;
            best_score = score;
            found = 1;

            // A position with no penalty which obstructs nothing cannot be bettered
            if (score <= 0) break;
        }
    }

    // No acceptable position was found for this label
    if (!found) return 1;

    // Add label to collision list
    if (add_to_collision_map) {
        chart_add_label_exclusion(p, s, placement.x_min, placement.x_max, placement.y_min, placement.y_max);
    }

    // Put label at origin and rotate as requested
    cairo_save(s->cairo_draw);
    cairo_translate(s->cairo_draw, placement.x_canvas_pivot, placement.y_canvas_pivot);
    cairo_rotate(s->cairo_draw, placement.rotation * M_PI / 180);

    // If <make_background> is set, we smear the background around the label with a dark colour
    if (make_background && s->plot_galaxy_map) {
        const double offset = 0.2 * s->mm;
        cairo_set_source_rgba(s->cairo_draw,
                              s->galaxy_col0.red, s->galaxy_col0.grn, s->galaxy_col0.blu,
                              s->galaxy_col0.alpha);
        for (double theta = 0; theta < 359.; theta += 30.) {
            cairo_move_to(s->cairo_draw,
                          placement.x_alignment_offset + offset * sin(theta * M_PI / 180),
                          placement.y_alignment_offset + offset * cos(theta * M_PI / 180));
            cairo_show_text(s->cairo_draw, label);
        }
    }

    // Render the text label itself
    cairo_set_source_rgba(s->cairo_draw, colour.red, colour.grn, colour.blu, colour.alpha);
    cairo_move_to(s->cairo_draw, placement.x_alignment_offset, placement.y_alignment_offset);
    cairo_show_text(s->cairo_draw, label);

    // Undo canvas coordinate transformation
    cairo_restore(s->cairo_draw);

    // Finished
    return 0;
}

//! label_boxes_overlap - Test whether two label bounding boxes overlap
//! \param [in] a - The first label placement
//! \param [in] b - The second label placement
//! \return - Boolean indicating whether the two bounding boxes overlap

static int label_boxes_overlap(const label_placement *a, const label_placement *b) {
    return (a->x_max > b->x_min) && (a->x_min < b->x_max) && (a->y_max > b->y_min) && (a->y_min < b->y_max);
}

//! chart_label_blocking_scores - For every possible position of every buffered label, work out how much placing the
//! label there would obstruct the labels which come after it in priority order. Each lower-priority label's possible
//! positions which the position overlaps are counted, weighted by one over the number of usable positions that label
//! has, so that taking a label's only free spot costs more than taking one of many. Positions which go outside the
//! plot, or collide with features already in the collision map (stars, lines, etc.), can never be used, and so are not
//! counted. The labels must already be sorted into priority order.
//! \param [in] p - A structure describing the status of the drawing surface
//! \param [out] label_first_candidate - For each label, the index of the score for its first possible position.
//! Must have space for one entry per buffered label.
//! \return - A newly malloced array of scores, indexed via <label_first_candidate>. NULL if there are no labels.

static double *chart_label_blocking_scores(const cairo_page *p, int *label_first_candidate) {
    // If there are no labels to place, there are no scores to compute
    const int label_count = p->labels_buffer_counter;
    if (label_count == 0) return NULL;

    // Count the possible positions of all the labels. These are stored in one flat list of "candidate" positions,
    // in which the positions of label <i> start at index <label_first_candidate[i]>.
    int candidate_count = 0;
    for (int i = 0; i < label_count; i++) {
        label_first_candidate[i] = candidate_count;
        candidate_count += p->labels_buffer[i].possible_position_count;
    }

    // Allocate storage for, respectively: the geometry of each candidate position; the label each candidate belongs
    // to; whether each candidate could ever be used; the weight given to each label's candidates; and the output
    // blocking score of each candidate, which starts at zero
    label_placement *placements = malloc(candidate_count * sizeof(label_placement));
    int *candidate_label = malloc(candidate_count * sizeof(int));
    int *usable = malloc(candidate_count * sizeof(int));
    double *weight = malloc(label_count * sizeof(double));
    double *blocking = calloc(candidate_count, sizeof(double));
    if ((placements == NULL) || (candidate_label == NULL) || (usable == NULL) || (weight == NULL) ||
        (blocking == NULL)) {
        stch_fatal(__FILE__, __LINE__, "Malloc fail");
        exit(1);
    }

    // All the labels belong to the same star chart, so take the plot extents from the first one
    const chart_config *s = p->labels_buffer[0].s;

    // Work out the bounding box of every possible position, and whether it could ever be used
    for (int i = 0; i < label_count; i++) {
        const label_buffer_item *x = &p->labels_buffer[i];
        int usable_count = 0;

        // The size of a label's bounding box depends on its font, so select the font before measuring it
        chart_label_select_font(x->s, x->font_size, x->font_bold, x->font_italic);

        for (int j = 0; j < x->possible_position_count; j++) {
            const int c = label_first_candidate[i] + j;
            candidate_label[c] = i;
            label_placement *pl = &placements[c];

            // A position is usable if it is finite, lies within the plot, and does not collide with anything already
            // in the collision map (stars, lines, etc.). Unusable positions can never be chosen, so they do not count
            // as being obstructed.
            usable[c] = (
                (chart_label_placement(x->s, x->label, x->possible_positions[j], x->multiple_labels,
                                       x->extra_margin, pl) == 0) &&
                (pl->x_min >= s->x_min) && (pl->x_max <= s->x_max) &&
                (pl->y_min >= s->y_min) && (pl->y_max <= s->y_max) &&
                (!chart_check_label_exclusion(p, pl->x_min, pl->x_max, pl->y_min, pl->y_max))
            );
            usable_count += usable[c];
        }

        // Each of this label's usable positions is weighted by one over the number of them, so that obstructing a
        // label's only usable position counts as much as obstructing all eight positions of a label which has eight
        weight[i] = (usable_count > 0) ? (1. / usable_count) : 0;
    }

    // Sort the usable positions into a uniform grid of cells covering the plot, so we only compare nearby positions.
    // The positions overlapping each cell are stored in a flat list <cell_members>, in which the members of cell
    // <n> are held at indices <cell_start[n]> to <cell_start[n + 1] - 1>.
    const int grid_size = 64;
    const int cell_count = grid_size * grid_size;
    int *cell_start = calloc(cell_count + 1, sizeof(int));
    int *cell_fill = calloc(cell_count, sizeof(int));
    if ((cell_start == NULL) || (cell_fill == NULL)) {
        stch_fatal(__FILE__, __LINE__, "Malloc fail");
        exit(1);
    }

    // Work out the size of each grid cell (star chart angular coordinates)
    const double cell_width = (s->x_max - s->x_min) / grid_size;
    const double cell_height = (s->y_max - s->y_min) / grid_size;

    // Macros to find which grid cell column / row contains a given x / y coordinate, clamped to the edges of the grid
#define CELL_X(v) ((int) gsl_max(0, gsl_min(grid_size - 1, floor(((v) - s->x_min) / cell_width))))
#define CELL_Y(v) ((int) gsl_max(0, gsl_min(grid_size - 1, floor(((v) - s->y_min) / cell_height))))

    // Count the usable positions overlapping each cell. Each count is stored one entry along, in <cell_start[n + 1]>,
    // so that the running total below turns the counts into the index at which each cell's list starts.
    for (int c = 0; c < candidate_count; c++) {
        if (!usable[c]) continue;
        const label_placement *pl = &placements[c];
        for (int gx = CELL_X(pl->x_min); gx <= CELL_X(pl->x_max); gx++)
            for (int gy = CELL_Y(pl->y_min); gy <= CELL_Y(pl->y_max); gy++) {
                cell_start[gx * grid_size + gy + 1]++;
            }
    }

    // Convert the counts into a running total, giving the start of each cell's list within <cell_members>
    for (int cell = 0; cell < cell_count; cell++) cell_start[cell + 1] += cell_start[cell];

    // Allocate the list of the usable positions overlapping each cell. <cell_start[cell_count]> is now the total
    // number of entries across all cells.
    int *cell_members = malloc(gsl_max(1, cell_start[cell_count]) * sizeof(int));
    if (cell_members == NULL) {
        stch_fatal(__FILE__, __LINE__, "Malloc fail");
        exit(1);
    }

    // List the usable positions overlapping each cell, using <cell_fill> to track how many entries each cell's list
    // has received so far
    for (int c = 0; c < candidate_count; c++) {
        if (!usable[c]) continue;
        const label_placement *pl = &placements[c];
        for (int gx = CELL_X(pl->x_min); gx <= CELL_X(pl->x_max); gx++)
            for (int gy = CELL_Y(pl->y_min); gy <= CELL_Y(pl->y_max); gy++) {
                const int cell = gx * grid_size + gy;
                cell_members[cell_start[cell] + cell_fill[cell]] = c;
                cell_fill[cell]++;
            }
    }

    // A position can share several cells with another, and must only be counted against it once. <last_counted>
    // records, for each position, which position it was last counted against.
    int *last_counted = malloc(candidate_count * sizeof(int));
    if (last_counted == NULL) {
        stch_fatal(__FILE__, __LINE__, "Malloc fail");
        exit(1);
    }
    for (int c = 0; c < candidate_count; c++) last_counted[c] = -1;

    // For each usable position, add up the weighted lower-priority positions it overlaps
    for (int c = 0; c < candidate_count; c++) {
        if (!usable[c]) continue;
        const label_placement *pl = &placements[c];

        // Look through all the grid cells this position overlaps
        for (int gx = CELL_X(pl->x_min); gx <= CELL_X(pl->x_max); gx++)
            for (int gy = CELL_Y(pl->y_min); gy <= CELL_Y(pl->y_max); gy++) {
                const int cell = gx * grid_size + gy;

                // Compare against each other position in this cell
                for (int k = cell_start[cell]; k < cell_start[cell + 1]; k++) {
                    const int other = cell_members[k];

                    // Only count positions of labels which come later in priority order, as these are the labels
                    // still to be placed when this one is placed. This also excludes the label's own positions.
                    if (candidate_label[other] <= candidate_label[c]) continue;

                    // Skip positions already counted against this one, via another shared cell
                    if (last_counted[other] == c) continue;
                    last_counted[other] = c;

                    // If the two positions overlap, add the other label's weight to this position's score
                    if (label_boxes_overlap(pl, &placements[other])) blocking[c] += weight[candidate_label[other]];
                }
            }
    }

#undef CELL_X
#undef CELL_Y

    // Free the working storage, and return the scores to the caller, who is responsible for freeing them
    free(placements);
    free(candidate_label);
    free(usable);
    free(weight);
    free(cell_start);
    free(cell_fill);
    free(cell_members);
    free(last_counted);
    return blocking;
}

//! chart_label_unbuffer - Render all of the text labels which have been buffered via calls to <chart_label_buffer>.
//! Labels are placed in order of priority. Each label is put in whichever of its acceptable positions least
//! obstructs the labels still to be placed.
//! \param [in|out] p - A structure describing the status of the drawing surface

void chart_label_unbuffer(cairo_page *p) {
    // Sort labels into order of priority
    qsort(p->labels_buffer, (size_t) p->labels_buffer_counter, sizeof(label_buffer_item), &chart_label_sorter);

    // Work out how much each possible label position would obstruct lower-priority labels
    int *label_first_candidate = malloc(gsl_max(1, p->labels_buffer_counter) * sizeof(int));
    if (label_first_candidate == NULL) {
        stch_fatal(__FILE__, __LINE__, "Malloc fail");
        exit(1);
    }
    const double *blocking = chart_label_blocking_scores(p, label_first_candidate);

    // Render all buffered labels in order of priority
    for (int i = 0; i < p->labels_buffer_counter; i++) {
        const label_buffer_item *x = &p->labels_buffer[i];
        chart_label(p, x->s, x->colour, x->label, x->possible_positions, x->possible_position_count,
                    x->multiple_labels, x->make_background, x->font_size, x->font_bold, x->font_italic,
                    x->extra_margin, x->must_display, x->add_to_collision_map,
                    blocking + label_first_candidate[i]);
    }

    free((void *) blocking);
    free(label_first_candidate);

    // Clear out label buffer
    p->labels_buffer_counter = 0;
    p->exclusion_region_counter = 0;
    p->exclusion_line_counter = 0;
}
