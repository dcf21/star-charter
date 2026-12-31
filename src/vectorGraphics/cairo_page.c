// cairo_page.c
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

#include <stdlib.h>
#include <stdio.h>
#include <errno.h>
#include <string.h>
#include <math.h>

#include <cairo/cairo.h>
#include <cairo/cairo-svg.h>
#include <cairo/cairo-ps.h>
#include <cairo/cairo-pdf.h>

#include <gsl/gsl_math.h>

#include "coreUtils/asciiDouble.h"
#include "coreUtils/errorReport.h"


#include "astroGraphics/ephemeris.h"

#include "settings/chart_config.h"

#include "vectorGraphics/cairo_page.h"
#include "vectorGraphics/label_arranger.h"

//! One quarter-turn in radians
#define DEG90  (90.*M_PI/180.)

//! One half-turn in radians
#define DEG180  (180.*M_PI/180.)

//! One three-quarter-turn in radians
#define DEG270  (270.*M_PI/180.)


//! axis_tick_list_init - Initialise an empty list of the labels to place along one of the axes of a star chart
//! \param [out] l - The list to initialise

static void axis_tick_list_init(axis_tick_list *l) {
    l->items = NULL;
    l->count = 0;
    l->capacity = 0;
}

//! axis_tick_list_append - Add a label to the list of the labels to place along one of the axes of a star chart
//! \param [in|out] l - The list of labels to add to
//! \param [in] position - The position of the label along the axis (tangent plane coordinates; radians)
//! \param [in] text - The text of the label, which is copied into the list

void axis_tick_list_append(axis_tick_list *l, const double position, const char *text) {
    // Grow the list if it is full, doubling its size each time to keep the cost of growing it small
    if (l->count >= l->capacity) {
        const int new_capacity = (l->capacity > 0) ? (2 * l->capacity) : 16;
        axis_tick *new_items = (axis_tick *) realloc(l->items, new_capacity * sizeof(axis_tick));
        if (new_items == NULL) {
            stch_fatal(__FILE__, __LINE__, "Malloc fail.");
            exit(1);
        }
        l->items = new_items;
        l->capacity = new_capacity;
    }

    l->items[l->count].position = position;
    snprintf(l->items[l->count].text, AXIS_TICK_TEXT_LENGTH, "%s", text);
    l->count++;
}

//! axis_tick_list_free - Free the storage used by a list of the labels to place along one of the axes of a chart
//! \param [in|out] l - The list to free, which is left empty

static void axis_tick_list_free(axis_tick_list *l) {
    free(l->items);
    axis_tick_list_init(l);
}

//! cairo_init - Initialise a cairo drawing surface to render a star chart onto
//! \param [out] p - A structure describing the status of the drawing surface
//! \param [in|out] s - Settings for the star chart we are to draw

//! chart_copyright_line_count - The number of lines in the copyright text beneath the chart. The sequence "\\n" (a
//! backslash followed by the letter n) in the copyright text starts a new line.
//! \param [in] s - Settings for the star chart we are drawing
//! \return - The number of lines of copyright text

int chart_copyright_line_count(const chart_config *s) {
    int count = 1;
    for (const char *c = s->copyright; (c = strstr(c, "\\n")) != NULL; c += 2) count++;
    return count;
}

//! chart_copyright_line_spacing - The vertical spacing of the lines of copyright text beneath the chart.
//! \param [in] s - Settings for the star chart we are drawing
//! \return - Line spacing (cm)

double chart_copyright_line_spacing(const chart_config *s) {
    return 0.42 * s->font_size;
}

void cairo_init(cairo_page *p, chart_config *s) {

    // Work out what graphics format we are producing from the extension of <s->output_filename>
    const int filename_len = (int) strlen(s->output_filename);
    const int filename_extension_start = (int) gsl_max(filename_len - 3, 0);

    if (str_cmp_no_case(s->output_filename + filename_extension_start, "svg") == 0) {
        s->output_format = SW_FORMAT_SVG;
    } else if (str_cmp_no_case(s->output_filename + filename_extension_start, "png") == 0) {
        s->output_format = SW_FORMAT_PNG;
    } else if (str_cmp_no_case(s->output_filename + filename_extension_start, "eps") == 0) {
        s->output_format = SW_FORMAT_EPS;
    } else if (str_cmp_no_case(s->output_filename + filename_extension_start, "pdf") == 0) {
        s->output_format = SW_FORMAT_PDF;

        // If a PDF file ends with the magic suffix '.multipage.pdf', output a multi-layer PDF with each layer
        // drawn on a separate page
        const int multipage_extension_start = (int) gsl_max(filename_len - 14, 0);
        if (str_cmp_no_case(s->output_filename + multipage_extension_start, ".multipage.pdf") == 0) {
            s->output_multiple_pages = 1;
        }
    } else {
        stch_fatal(__FILE__, __LINE__, "Could not determine output format from file extension.");
    }

    // Some useful units of size / width
    const double png_dpi = 200;
    const double vector_dpi = 72;
    if (s->dpi <= 0) {
        s->dpi = (s->output_format == SW_FORMAT_PNG) ? png_dpi : vector_dpi;  // pixels / inch
    }
    s->pt = s->dpi / 72;  // pixels / pt
    s->cm = 0.393701 * s->dpi;  // pixels / cm
    s->mm = s->cm * 0.1;  // pixels / mm
    s->line_width_base = 0.5 * s->pt; // standard line width

    // Work out the bounding box of the canvas to draw the star chart onto
    const int have_title = strcmp(s->title, "") != 0;
    // If we're not writing coordinate labels around the edges of the chart, we don't need margins to hold them
    s->canvas_offset_x = s->axis_tick_labels ? 1.6 : 0.2;
    s->canvas_offset_y = have_title ? 1.4 : (s->axis_tick_labels ? 0.7 : 0.2);
    s->canvas_tick_gap = (s->show_grid_lines && s->axis_tick_labels) ? 0.5 : 0;
    s->canvas_width = (s->width + 2 * s->canvas_offset_x) * s->cm;
    s->canvas_height = (s->width * s->aspect + s->canvas_offset_y + 0.7 + s->canvas_tick_gap +
                        (chart_copyright_line_count(s) - 1) * chart_copyright_line_spacing(s)) * s->cm;

    // Add space to the bounding box for legend items which go beneath the star chart
    double legend_y_pos_left = 0;
    double legend_y_pos_right = 0;
    double legend_right_width = 0;

    // If we're showing a table of the object's magnitude, measure that now
    if (s->ephemeris_table) {
        const double ephemeris_table_height = draw_ephemeris_table(s, 0, 0, &legend_right_width);
        legend_y_pos_right += (ephemeris_table_height - 1) * s->cm;
    }

    // Calculate height of the magnitude key
    if (s->magnitude_key) {
        // Work out how many rows of magnitude key there will be
        const double w_tag = 3.8 * s->font_size;
        const double w_item = 1.5 * s->font_size;

        // The number of items in the magnitude key
        const int n_items = (int) floor((s->mag_min - s->mag_highest) / s->mag_step);

        // The number of columns we can fit in the magnitude key, spanning the full width of the star chart
        int n_columns = (int) floor((s->width - legend_right_width - w_tag) / w_item);
        if (n_columns < 1) n_columns = 1;
        if (n_columns > n_items + 1) n_columns = n_items + 1;

        // Work out how many rows we need
        s->magnitude_key_rows = (int) ceil((n_items + 1.0) / n_columns);

        // And how much vertical height they will take up
        legend_y_pos_left += (s->magnitude_key_rows * 0.8) * s->cm;
    }

    if (s->great_circle_key) legend_y_pos_left += 1.0 * s->cm;
    if (s->dso_symbol_key) legend_y_pos_left += 1.0 * s->cm;

    // Calculate full height of the drawing canvas
    s->canvas_height += gsl_max(legend_y_pos_left, legend_y_pos_right);
    s->legend_right_column_width = legend_right_width;

    // Check that requested output path is writable
    {
        FILE *f = fopen(s->output_filename, "wb");
        if (f == NULL) {
            char buffer[LSTR_LENGTH];
            snprintf(buffer, LSTR_LENGTH, "Could not open <%s> for writing.\nError: %d (%s)\n",
                     s->output_filename, errno, strerror(errno));
            stch_fatal(__FILE__, __LINE__, buffer);
            exit(1);
        }
        fclose(f);
    }

    // Create cairo drawing surface of the appropriate graphics type
    switch (s->output_format) {
        case SW_FORMAT_SVG:
            s->cairo_surface = cairo_svg_surface_create(s->output_filename, s->canvas_width, s->canvas_height);
            break;
        case SW_FORMAT_PNG:
            s->cairo_surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32,
                                                          (int) s->canvas_width,
                                                          (int) s->canvas_height);
            break;
        case SW_FORMAT_EPS:
            s->cairo_surface = cairo_ps_surface_create(s->output_filename, s->canvas_width, s->canvas_height);
            cairo_ps_surface_set_eps(s->cairo_surface, 1);
            break;
        case SW_FORMAT_PDF:
            s->cairo_surface = cairo_pdf_surface_create(s->output_filename, s->canvas_width, s->canvas_height);
            break;
    }

    // Check that surface was created
    const int cairo_status = cairo_surface_status(s->cairo_surface);
    if (cairo_status != 0) {
        snprintf(temp_err_string, 4096, "Could not create output file. Error was: %s.",
                 cairo_status_to_string(cairo_status));
        stch_fatal(__FILE__, __LINE__, temp_err_string);
        exit(1);
    }

    // Initialise empty lists of labels we will put on the edges of the star chart
    axis_tick_list_init(&p->x_labels);
    axis_tick_list_init(&p->x2_labels);
    axis_tick_list_init(&p->y_labels);
    axis_tick_list_init(&p->y2_labels);

    // Create a buffer into which we write all the text labels we are to write
    // We buffer them in order that we can plot them in order of priority, not the order in which they are added to
    // the buffer. We remove any labels which cannot be printed without overlapping with other labels
    p->labels_buffer = (label_buffer_item *) malloc(MAX_LABELS * sizeof(label_buffer_item));
    p->labels_buffer_counter = 0;

    // A list of the rectangular outlines of all the labels we've already written, such that no future labels are
    // allowed in these regions.
    p->exclusion_regions = (exclusion_region *) malloc(MAX_EXCLUSION_REGIONS * sizeof(exclusion_region));
    p->exclusion_region_counter = 0;

    // A list of the line segments drawn on the chart which future labels are not allowed to overlap
    p->exclusion_lines = (exclusion_line *) malloc(MAX_EXCLUSION_LINES * sizeof(exclusion_line));
    p->exclusion_line_counter = 0;

    if ((p->labels_buffer == NULL) || (p->exclusion_regions == NULL) || (p->exclusion_lines == NULL)) {
        stch_fatal(__FILE__, __LINE__, "Malloc fail.");
        exit(1);
    }

    // Create a cairo drawing context
    s->cairo_draw = cairo_create(s->cairo_surface);
    cairo_set_source_rgb(s->cairo_draw, 0, 0, 0);

    // While we're drawing the star chart, clip graphics operations to the plot area. This prevents text labels
    // spilling over the edges.
    if (!s->output_multiple_pages) {
        cairo_save(s->cairo_draw);

        if ((s->projection == SW_PROJECTION_SPHERICAL) || (s->projection == SW_PROJECTION_ALTAZ)) {
            cairo_arc(s->cairo_draw,
                      (s->canvas_offset_x + s->width / 2) * s->cm,
                      (s->canvas_offset_y + s->width / 2 * s->aspect) * s->cm,
                      s->width * s->cm / s->wlin,
                      0, 2 * M_PI);

        } else {
            cairo_rectangle(s->cairo_draw,
                            s->canvas_offset_x * s->cm, s->canvas_offset_y * s->cm,
                            s->width * s->cm, s->width * s->aspect * s->cm);
        }

        cairo_clip(s->cairo_draw);
    }
}

//! plot_background_image - Render a PNG image in the background behind a star chart
//! \param [in] s - Settings for the star chart we are drawing

void plot_background_image(const chart_config *s) {
    // If the filename of the image is empty, render no image
    if (s->photo_filename[0] == '\0') return;

    // Load background image
    cairo_surface_t *surface = cairo_image_surface_create_from_png(s->photo_filename);

    // Check that surface is OK
    const int cairo_status = cairo_surface_status(surface);
    if (cairo_status != 0) {
        snprintf(temp_err_string, 4096, "Could not read background image <%s>. Error was: %s.",
                 s->photo_filename, cairo_status_to_string(cairo_status));
        stch_fatal(__FILE__, __LINE__, temp_err_string);
        exit(1);
    }

    // Read the pixel dimensions of the image we are to paint
    const int width = cairo_image_surface_get_width(surface);
    const int height = cairo_image_surface_get_height(surface);

    // We need to do some coordinate transformations in order to display the image at the right scale...
    cairo_save(s->cairo_draw);

    // Move our coordinate system so the top-left of the star chart is at (0,0), and the star chart's dimensions
    // match those of the PNG image we're about to paint behind it
    cairo_translate(s->cairo_draw, s->canvas_offset_x * s->cm, s->canvas_offset_y * s->cm);
    cairo_scale(s->cairo_draw, (s->width * s->cm) / width, (s->width * s->aspect * s->cm) / height);

    // Paint PNG image onto destination canvas, where it fills up a space of dimensions width x height
    cairo_set_source_surface(s->cairo_draw, surface, 0, 0);
    cairo_rectangle(s->cairo_draw, 0, 0, width, height);
    cairo_fill(s->cairo_draw);

    // Undo the coordinate transformations
    cairo_restore(s->cairo_draw);
    cairo_set_source_rgb(s->cairo_draw, 0, 0, 0);

    // Destroy surface we created
    cairo_surface_finish(surface);
    cairo_surface_destroy(surface);
}

//! move_to_next_page - When rendering a multi-page PDF, move to drawing the next page
//! \param [in] s - Settings for the star chart we are drawing
void move_to_next_page(const chart_config *s) {
    // Super-impose a line around the edge of the plot
    draw_chart_edge_line(s);

    // Move to next page
    cairo_surface_show_page(s->cairo_surface);
}

//! draw_chart_edge_line - Draw the line around the edge of the star chart.
//! \param [in] s - Settings for the star chart we are drawing
//! \param [in] bleed_margin - Step inside the edge of the chart by this amount of bleed margin, in cm

void chart_edge_line_path(const chart_config *s, const double bleed_margin) {
    // Create path outlining the chart
    if ((s->projection == SW_PROJECTION_SPHERICAL) || (s->projection == SW_PROJECTION_ALTAZ)) {
        // On alt/az charts, the chart has a circular shape
        cairo_arc(s->cairo_draw,
                  (s->canvas_offset_x + s->width / 2) * s->cm,
                  (s->canvas_offset_y + s->width / 2 * s->aspect) * s->cm,
                  (s->width / s->wlin - bleed_margin) * s->cm,
                  0, 2 * M_PI
        );
    } else {
        // On all other projections, the chart is rectangular
        cairo_rectangle(s->cairo_draw,
                        (s->canvas_offset_x + bleed_margin) * s->cm,
                        (s->canvas_offset_y + bleed_margin) * s->cm,
                        (s->width - 2 * bleed_margin) * s->cm,
                        (s->width * s->aspect - 2 * bleed_margin) * s->cm
        );
    }
}

//! draw_chart_edge_line - Draw the line around the edge of the star chart.
//! \param [in] s - Settings for the star chart we are drawing

void draw_chart_edge_line(const chart_config *s) {
    // Draw outline of chart
    cairo_set_source_rgba(s->cairo_draw,
                          s->chart_edge_line_col.red, s->chart_edge_line_col.grn, s->chart_edge_line_col.blu,
                          s->chart_edge_line_col.alpha);
    cairo_set_line_width(s->cairo_draw, s->chart_edge_line_width * s->line_width_base);
    cairo_new_path(s->cairo_draw);
    chart_edge_line_path(s, 0);
    cairo_stroke(s->cairo_draw);
}

//! draw_chart_edging - Draw the lines and labels around the edge of the star chart. First, we stop clipping the
//! drawing context to the star chart area.
//! \param [in|out] p - A structure describing the status of the drawing surface
//! \param [in] s - Settings for the star chart we are drawing

void draw_chart_edging(cairo_page *p, chart_config *s) {
    cairo_text_extents_t extents;

    // Stop clipping to the plot area
    if (!s->output_multiple_pages) cairo_restore(s->cairo_draw);

    // Select a font
    cairo_select_font_face(s->cairo_draw, s->font_family, CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_NORMAL);

    // Draw title at top
    cairo_set_font_size(s->cairo_draw, 4.5 * s->mm * s->font_size);
    cairo_text_extents(s->cairo_draw, s->title, &extents);
    cairo_move_to(s->cairo_draw,
                  s->canvas_width / 2 - (extents.width / 2 + extents.x_bearing),
                  s->canvas_offset_y * s->cm * 0.32 - (extents.height / 2 + extents.y_bearing));
    cairo_show_text(s->cairo_draw, s->title);

    // Draw outline of chart
    draw_chart_edge_line(s);

    // Label the edges of the chart
    if ((s->projection == SW_PROJECTION_SPHERICAL) || (s->projection == SW_PROJECTION_ALTAZ)) {
        // On alt/az charts, write the cardinal points around the edge of the chart
        if ((s->projection == SW_PROJECTION_ALTAZ) && (s->cardinals)) {
            const double dh = 1.05, dv = 1.08;
            const double a = s->position_angle * M_PI / 180;
            const colour black = (colour) {0, 0, 0, 1};
            chart_label(p, s, black, "N",
                        &(label_position)
                                {-dh * sin(a), -dv * cos(a), 0, 0, 0, 0, -1},
                        1, 0, 0, 2.5, 1, 0, 0, 1, 0, 0, 1, NULL);
            chart_label(p, s, black, "E",
                        &(label_position)
                                {-dh * sin(a + DEG90), -dv * cos(a + DEG90), 0, 0, 0, 0, -1},
                        1, 0, 0, 2.5, 1, 0, 0, 1, 0, 0, 1, NULL);
            chart_label(p, s, black, "S",
                        &(label_position)
                                {-dh * sin(a + DEG180), -dv * cos(a + DEG180), 0, 0, 0, 0, 1},
                        1, 0, 0, 2.5, 1, 0, 0, 1, 0, 0, 1, NULL);
            chart_label(p, s, black, "W",
                        &(label_position)
                                {-dh * sin(a + DEG270), -dv * cos(a + DEG270), 0, 0, 0, 0, 1},
                        1, 0, 0, 2.5, 1, 0, 0, 1, 0, 0, 1, NULL);
        }

    } else {
        // If requested, write "Right ascension" on the horizontal axis, and "Declination" on the vertical axis
        if (s->axis_label) {
            const char *x_label = "Right ascension";
            cairo_set_source_rgb(s->cairo_draw, 0, 0, 0);
            cairo_set_font_size(s->cairo_draw, 2 * s->mm * s->font_size);
            cairo_text_extents(s->cairo_draw, x_label, &extents);
            cairo_move_to(s->cairo_draw,
                          s->canvas_width / 2 - (extents.width / 2 + extents.x_bearing),
                          (s->canvas_offset_y * 1.6 + s->width * s->aspect) * s->cm
                          - (extents.height / 2 + extents.y_bearing)
            );
            cairo_show_text(s->cairo_draw, x_label);

            const char *y_label = "Declination";
            cairo_text_extents(s->cairo_draw, y_label, &extents);
            cairo_save(s->cairo_draw);
            cairo_translate(s->cairo_draw,
                            s->canvas_offset_x * s->cm * 0.4,
                            (s->canvas_offset_y + s->width * s->aspect / 2) * s->cm
            );
            cairo_rotate(s->cairo_draw, -DEG90);
            cairo_move_to(s->cairo_draw,
                          -(extents.width / 2 + extents.x_bearing),
                          -(extents.height / 2 + extents.y_bearing)
            );
            cairo_show_text(s->cairo_draw, y_label);
            cairo_restore(s->cairo_draw);
        }
    }
}

//! fetch_canvas_coordinates - Convert the point (x_in, y_in) in tangent-plane coordinates, into physical coordinates
//! on the cairo page.
//! \param [out] x_out - The physical x coordinate (cairo coordinates)
//! \param [out] y_out - The physical y coordinate (cairo coordinates)
//! \param [in] x_in - The star chart x coordinate (tangent plane coordinates; radians)
//! \param [in] y_in - The star chart y coordinate (tangent plane coordinates; radians)
//! \param [in] s - Settings for the star chart we are drawing

void fetch_canvas_coordinates(double *x_out, double *y_out, const double x_in, const double y_in,
                              const chart_config *s) {
    *x_out = ((x_in - s->x_min) / (s->x_max - s->x_min) * s->width + s->canvas_offset_x) * s->cm;
    *y_out = ((y_in - s->y_min) / (s->y_max - s->y_min) * s->width * s->aspect + s->canvas_offset_y) * s->cm;
}

//! fetch_graph_coordinates - Convert the point (x_in, y_in) in physical coordinates, into tangent-plane coordinates
//! on the cairo page.
//! \param [in] x_in - The physical x coordinate (cairo coordinates)
//! \param [in] y_in - The physical y coordinate (cairo coordinates)
//! \param [out] x_out - The star chart x coordinate (tangent plane coordinates; radians)
//! \param [out] y_out - The star chart y coordinate (tangent plane coordinates; radians)
//! \param [in] s - Settings for the star chart we are drawing

void fetch_graph_coordinates(const double x_in, const double y_in, double *x_out, double *y_out,
                             const chart_config *s) {
    *x_out = (x_in / s->cm - s->canvas_offset_x) / s->width * (s->x_max - s->x_min) + s->x_min;
    *y_out = (y_in / s->cm - s->canvas_offset_y) / (s->width * s->aspect) * (s->y_max - s->y_min) + s->y_min;
}

//! chart_ticks_draw - Draw labels such as right ascensions and declinations around the edge of the star chart. Each
//! call to this function handles one edge of the star chart.
//! \param [in|out] p - A structure describing the status of the drawing surface
//! \param [in] s - Settings for the star chart we are drawing
//! \param [in] labels - The list of labels to write along this edge of the star chart
//! \param [in] axis - One of ("x", "y", "x2", "y2") indicating whether this is the (bottom, left, top, right) edge

void chart_ticks_draw(cairo_page *p, chart_config *s, const axis_tick_list *labels, const char *axis) {
    cairo_text_extents_t extents;

    // Set the colour and font size for the labels
    cairo_set_source_rgb(s->cairo_draw, 0, 0, 0);
    cairo_set_font_size(s->cairo_draw, 3.2 * s->mm * s->font_size);

    // Loop over all the labels on this edge of the plot
    for (int j = 0; j < labels->count; j++) {
        const char *tic_text = labels->items[j].text;
        const double tic_pos = labels->items[j].position;
        double x_canvas, y_canvas;
        cairo_text_extents(s->cairo_draw, tic_text, &extents);

        if (strcmp(axis, "x") == 0) {
            // Calculate coordinates of this label
            y_canvas = (s->canvas_offset_y + s->width * s->aspect + 0.2) * s->cm;
            x_canvas = (s->canvas_offset_x + s->width * (tic_pos - s->x_min) / (s->x_max - s->x_min)) * s->cm;

            // Check that this label does not collide with previous labels
            const double x_min = x_canvas - extents.width / 2;
            const double x_max = x_canvas + extents.width / 2;
            const double y_min = y_canvas - extents.height / 2;
            const double y_max = y_canvas + extents.height / 2;
            if (chart_check_label_exclusion(p, x_min, x_max, y_min, y_max)) continue;
            chart_add_label_exclusion(p, s, x_min, x_max, y_min, y_max);

            // Write a label on the bottom edge of the chart
            cairo_save(s->cairo_draw);
            cairo_translate(s->cairo_draw, x_canvas, y_canvas);
            cairo_rotate(s->cairo_draw, s->x_label_slant * M_PI / 180);
            cairo_move_to(s->cairo_draw, -extents.width / 2 - extents.x_bearing, -extents.y_bearing);
            cairo_show_text(s->cairo_draw, tic_text);
            cairo_restore(s->cairo_draw);
        } else if (strcmp(axis, "x2") == 0) {
            // Calculate coordinates of this label
            y_canvas = (s->canvas_offset_y - 0.2) * s->cm;
            x_canvas = (s->canvas_offset_x + s->width * (tic_pos - s->x_min) / (s->x_max - s->x_min)) * s->cm;

            // Check that this label does not collide with previous labels
            const double x_min = x_canvas - extents.width / 2;
            const double x_max = x_canvas + extents.width / 2;
            const double y_min = y_canvas - extents.height / 2;
            const double y_max = y_canvas + extents.height / 2;
            if (chart_check_label_exclusion(p, x_min, x_max, y_min, y_max)) continue;
            chart_add_label_exclusion(p, s, x_min, x_max, y_min, y_max);

            // Write a label on the top edge of the chart
            cairo_save(s->cairo_draw);
            cairo_translate(s->cairo_draw, x_canvas, y_canvas);
            cairo_rotate(s->cairo_draw, s->x_label_slant * M_PI / 180);
            cairo_move_to(s->cairo_draw, -extents.width / 2 - extents.x_bearing, -extents.height - extents.y_bearing);
            cairo_show_text(s->cairo_draw, tic_text);
            cairo_restore(s->cairo_draw);
        } else if (strcmp(axis, "y") == 0) {
            // Calculate coordinates of this label
            x_canvas = (s->canvas_offset_x - 0.2) * s->cm;
            y_canvas =
                    (s->canvas_offset_y + s->width * s->aspect * (tic_pos - s->y_min) / (s->y_max - s->y_min)) * s->cm;

            // Check that this label does not collide with previous labels
            const double x_min = x_canvas - extents.width / 2;
            const double x_max = x_canvas + extents.width / 2;
            const double y_min = y_canvas - extents.height / 2;
            const double y_max = y_canvas + extents.height / 2;
            if (chart_check_label_exclusion(p, x_min, x_max, y_min, y_max)) continue;
            chart_add_label_exclusion(p, s, x_min, x_max, y_min, y_max);

            // Write a label on the left edge of the chart
            cairo_save(s->cairo_draw);
            cairo_translate(s->cairo_draw, x_canvas, y_canvas);
            cairo_rotate(s->cairo_draw, s->y_label_slant * M_PI / 180);
            cairo_move_to(s->cairo_draw, -extents.width - extents.x_bearing, -extents.height / 2 - extents.y_bearing);
            cairo_show_text(s->cairo_draw, tic_text);
            cairo_restore(s->cairo_draw);
        } else if (strcmp(axis, "y2") == 0) {
            // Calculate coordinates of this label
            x_canvas = (s->canvas_offset_x + s->width + 0.2) * s->cm;
            y_canvas =
                    (s->canvas_offset_y + s->width * s->aspect * (tic_pos - s->y_min) / (s->y_max - s->y_min)) * s->cm;

            // Check that this label does not collide with previous labels
            const double x_min = x_canvas - extents.width / 2;
            const double x_max = x_canvas + extents.width / 2;
            const double y_min = y_canvas - extents.height / 2;
            const double y_max = y_canvas + extents.height / 2;
            if (chart_check_label_exclusion(p, x_min, x_max, y_min, y_max)) continue;
            chart_add_label_exclusion(p, s, x_min, x_max, y_min, y_max);

            // Write a label on the right edge of the chart
            cairo_save(s->cairo_draw);
            cairo_translate(s->cairo_draw, x_canvas, y_canvas);
            cairo_rotate(s->cairo_draw, s->y_label_slant * M_PI / 180);
            cairo_move_to(s->cairo_draw, -extents.x_bearing, -extents.height / 2 - extents.y_bearing);
            cairo_show_text(s->cairo_draw, tic_text);
            cairo_restore(s->cairo_draw);
        }
    }
}

//! chart_finish - Finish drawing a star chart onto a cairo drawing surface. If needed, write it to disk now.
//! \param [in|out] p - A structure describing the status of the drawing surface
//! \param [in] s - Settings for the star chart we are drawing
//! \return - Zero on success

int chart_finish(cairo_page *p, chart_config *s) {
    // Plot buffered labels in order of ascending magnitude
    chart_label_unbuffer(p);

    // Reset font weight
    cairo_select_font_face(s->cairo_draw, s->font_family, CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_NORMAL);

    // Write copyright text, starting a new line at each "\\n"
    cairo_set_font_size(s->cairo_draw, 3.0 * s->mm * s->font_size);
    cairo_set_source_rgb(s->cairo_draw, 0, 0, 0);
    {
        const char *line_start = s->copyright;
        for (int line_number = 0; ; line_number++) {
            const char *line_end = strstr(line_start, "\\n");
            char line[FNAME_LENGTH];
            const int line_length = (line_end == NULL) ? (int) strlen(line_start) : (int) (line_end - line_start);
            snprintf(line, FNAME_LENGTH, "%.*s", line_length, line_start);
            cairo_move_to(s->cairo_draw,
                          (s->canvas_offset_x * 0.5) * s->cm,
                          (s->canvas_offset_y + 0.7 + s->canvas_tick_gap +
                           +s->width * s->aspect
                           + s->copyright_gap - 0.2
                           + s->copyright_gap_2
                           + line_number * chart_copyright_line_spacing(s)) * s->cm);
            cairo_show_text(s->cairo_draw, line);
            if (line_end == NULL) break;
            line_start = line_end + 2;
        }
    }

    // Write lists of ticks to put on axes
    if (s->axis_tick_labels) {
        chart_ticks_draw(p, s, &p->x_labels, "x");
        chart_ticks_draw(p, s, &p->y_labels, "y");
        chart_ticks_draw(p, s, &p->x2_labels, "x2");
        chart_ticks_draw(p, s, &p->y2_labels, "y2");
    }

    // Free the storage used by the lists of labels
    axis_tick_list_free(&p->x_labels);
    axis_tick_list_free(&p->x2_labels);
    axis_tick_list_free(&p->y_labels);
    axis_tick_list_free(&p->y2_labels);
    free(p->labels_buffer);
    free(p->exclusion_regions);
    free(p->exclusion_lines);
    p->labels_buffer = NULL;
    p->exclusion_regions = NULL;
    p->exclusion_lines = NULL;

    // Close cairo drawing context
    cairo_destroy(s->cairo_draw);

    if (s->output_format == SW_FORMAT_PNG) {
        int cairo_status = cairo_surface_write_to_png(s->cairo_surface, s->output_filename);
        if (cairo_status != 0) {
            snprintf(temp_err_string, 4096, "Could not create PNG file. Error was: %s.",
                     cairo_status_to_string(cairo_status));
            stch_fatal(__FILE__, __LINE__, temp_err_string);
            exit(1);
        }

        // Check that surface is OK
        cairo_status = cairo_surface_status(s->cairo_surface);
        if (cairo_status != 0) {
            snprintf(temp_err_string, 4096, "Could not create output file. Error was: %s.",
                     cairo_status_to_string(cairo_status));
            stch_fatal(__FILE__, __LINE__, temp_err_string);
            exit(1);
        }
    }

    cairo_surface_finish(s->cairo_surface);
    cairo_surface_destroy(s->cairo_surface);
    s->cairo_surface = NULL;

    return 0;
}
