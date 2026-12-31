// lineDraw.c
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
#include <math.h>
#include <string.h>

#include <gsl/gsl_math.h>


#include "mathsTools/projection.h"
#include "mathsTools/sphericalTrig.h"
#include "settings/chart_config.h"

#include "vectorGraphics/lineDraw.h"
#include "vectorGraphics/cairo_page.h"
#include "vectorGraphics/label_arranger.h"

//! list_add_tick - Add a label to one of the axes of a star chart, indicating a particular RA or Dec
//! \param [out] l - The list of labels to go along a particular axis of a chart
//! \param [in] x - The position along the axis where this label should be placed
//! \param [in] label - The new label to place on this axis

static void list_add_tick(axis_tick_list *l, const double x, const char *label) {
    if (l == NULL) return;
    if (label == NULL) return;
    axis_tick_list_append(l, x, label);
}

//! truncate_at_axis - Take a line segment which passes outside the boundary of the star chart, and truncate it at the
//! edge of the chart. Also, if this line has a text label associated with it, then place a label on the axis where
//! this line meets it, typically denoting the RA or the Dec being traced by this line.
//! \param [out] xout - The x coordinate (plot coordinates) of the intersection between this line and the edge of the
//! chart.
//! \param [out] yout - The y coordinate (plot coordinates) of the intersection between this line and the edge of the
//! chart.
//! \param [in] x0 - The x coordinate (plot coordinates) of the start of the line.
//! \param [in] y0 - The y coordinate (plot coordinates) of the start of the line.
//! \param [in] x1 - The x coordinate (plot coordinates) of the end of the line.
//! \param [in] y1 - The y coordinate (plot coordinates) of the end of the line.
//! \param [in] xmin - The left-most limit of the horizontal axis of the star chart (plot coordinates)
//! \param [in] xmax - The right-most limit of the horizontal axis of the star chart (plot coordinates)
//! \param [in] ymin - The bottom-most limit of the vertical axis of the star chart (plot coordinates)
//! \param [in] ymax - The top-most limit of the vertical axis of the star chart (plot coordinates)
//! \param [in] label - The string label associated with this line
//! \param [out] xlabels - The list of labels to place on the bottom edge of the chart
//! \param [out] x2labels - The list of labels to place on the top edge of the chart
//! \param [out] ylabels - The list of labels to place on the left edge of the chart
//! \param [out] y2labels - The list of labels to place on the right edge of the chart

void truncate_at_axis(double *xout, double *yout, const double x0, const double y0, const double x1, const double y1,
                      const double xmin, const double xmax, const double ymin, const double ymax, char *label,
                      axis_tick_list *xlabels, axis_tick_list *x2labels, axis_tick_list *ylabels,
                      axis_tick_list *y2labels) {
    double x, y;

    // Snap points which are very close to the edges to the edges, to ensure they create ticks
    const double snap_margin = fabs(xmax - xmin) * 1e-6;

    if (x1 != x0) {
        // Look for intersection with left edge of chart
        y = (xmin - x0) * (y1 - y0) / (x1 - x0) + y0;
        if (
                (y <= gsl_max(y0, y1) + snap_margin) &&
                (y >= gsl_min(y0, y1) - snap_margin) &&
                (xmin <= gsl_max(x1, x0) + snap_margin) &&
                (xmin >= gsl_min(x1, x0) - snap_margin)
                ) {
            list_add_tick(ylabels, y, label);
            *xout = xmin;
            *yout = y;
            return;
        }
        // Look for intersection with right edge of chart
        y = (xmax - x0) * (y1 - y0) / (x1 - x0) + y0;
        if (
                (y <= gsl_max(y0, y1) + snap_margin) &&
                (y >= gsl_min(y0, y1) - snap_margin) &&
                (xmax <= gsl_max(x1, x0) + snap_margin) &&
                (xmax >= gsl_min(x1, x0) - snap_margin)
                ) {
            list_add_tick(y2labels, y, label);
            *xout = xmax;
            *yout = y;
            return;
        }
    }

    if (y1 != y0) {
        // Look for intersection with top edge of chart
        x = (ymin - y0) * (x1 - x0) / (y1 - y0) + x0;
        if (
                (x <= gsl_max(x0, x1) + snap_margin) &&
                (x >= gsl_min(x0, x1) - snap_margin) &&
                (ymin <= gsl_max(y1, y0) + snap_margin) &&
                (ymin >= gsl_min(y1, y0) - snap_margin)
                ) {
            list_add_tick(xlabels, x, label);
            *xout = x;
            *yout = ymin;
            return;
        }
        // Look for intersection with bottom edge of chart
        x = (ymax - y0) * (x1 - x0) / (y1 - y0) + x0;
        if (
                (x <= gsl_max(x0, x1) + snap_margin) &&
                (x >= gsl_min(x0, x1) - snap_margin) &&
                (ymax <= gsl_max(y1, y0) + snap_margin) &&
                (ymax >= gsl_min(y1, y0) - snap_margin)
                ) {
            list_add_tick(x2labels, x, label);
            *xout = x;
            *yout = ymax;
            return;
        }
    }

    // If no intersection found, then simply return the position of the start of the line
    *xout = x0;
    *yout = y0;
}

//! ld_init - Initialise this module for drawing lines on star charts
//! \param [in|out] self - The <line_drawer> structure used to hold data about this line drawing module instance.
//! \param [in] s - A <chart_config> structure defining the properties of the star chart to be drawn.
//! \param [in] xlabels - The list of labels to place on the bottom edge of the chart
//! \param [in] x2labels - The list of labels to place on the top edge of the chart
//! \param [in] ylabels - The list of labels to place on the left edge of the chart
//! \param [in] y2labels - The list of labels to place on the right edge of the chart

void ld_init(line_drawer *self, chart_config *s, axis_tick_list *xlabels, axis_tick_list *x2labels,
             axis_tick_list *ylabels, axis_tick_list *y2labels) {
    self->label = NULL;
    self->label_on_x = 1;
    self->label_on_y = 1;
    self->penup = 1;
    self->haddata = 0;
    self->xmin = s->x_min;
    self->xmax = s->x_max;
    self->ymin = s->y_min;
    self->ymax = s->y_max;
    self->xlabels = xlabels;
    self->x2labels = x2labels;
    self->ylabels = ylabels;
    self->y2labels = y2labels;
    self->s = s;
    self->wlin = s->wlin;
    self->xold = GSL_NAN;
    self->yold = GSL_NAN;
    self->label_exclusion_page = NULL;
    self->label_exclusion_weight = 0;
    self->x_path_end = GSL_NAN;
    self->y_path_end = GSL_NAN;
    ld_pen_up(self, GSL_NAN, GSL_NAN, NULL, 1);
    cairo_set_line_width(s->cairo_draw, 1.0 * s->line_width_base);
}

//! ld_label - Set a text label to be associated with the next line we draw on the star chart
//! \param [in|out] self - The <line_drawer> structure used to hold data about this line drawing module instance.
//! \param [in] l - The text label to be associated with the next line we draw
//! \param [in] label_on_x - Boolean indicating whether this label is allowed to be written on horizontal axes
//! \param [in] label_on_y - Boolean indicating whether this label is allowed to be written on vertical axes

void ld_label(line_drawer *self, char *l, int label_on_x, int label_on_y) {
    self->label = l;
    self->label_on_x = label_on_x;
    self->label_on_y = label_on_y;
}

//! ld_label_exclusion - Select whether the lines we draw should be added to the label collision map, so that text
//! labels avoid them
//! \param [in|out] self - The <line_drawer> structure used to hold data about this line drawing module instance.
//! \param [in] page - The page whose label collision map lines should be added to, or NULL to stop adding them
//! \param [in] weight - The cost of a label being struck through by these lines, relative to overlapping a star or
//! another label. A label which is crossed from top to bottom by a line incurs this cost once; a label which a line
//! runs along incurs it in proportion to the length of line within the label.

void ld_label_exclusion(line_drawer *self, cairo_page *page, const double weight) {
    self->label_exclusion_page = page;
    self->label_exclusion_weight = weight;
}

//! ld_path_to - Internal function to extend the current path to a point, adding the new line segment to the label
//! collision map if requested
//! \param [in|out] self - The <line_drawer> structure used to hold data about this line drawing module instance.
//! \param [in] x - The x coordinate (plot coordinates) of the point to move to
//! \param [in] y - The y coordinate (plot coordinates) of the point to move to

static void ld_path_to(line_drawer *self, const double x, const double y) {
    double x_canvas, y_canvas;
    fetch_canvas_coordinates(&x_canvas, &y_canvas, x, y, self->s);
    if (!self->haddata) {
        cairo_new_path(self->s->cairo_draw);
        cairo_move_to(self->s->cairo_draw, x_canvas, y_canvas);
    } else cairo_line_to(self->s->cairo_draw, x_canvas, y_canvas);
    self->haddata = 1;

    // Record the line segment we have just drawn, so that labels avoid it
    if ((self->label_exclusion_page != NULL) && gsl_finite(self->x_path_end) && gsl_finite(self->y_path_end)) {
        chart_add_label_exclusion_line(self->label_exclusion_page, self->x_path_end, self->y_path_end, x, y,
                                       self->label_exclusion_weight);
    }
    self->x_path_end = x;
    self->y_path_end = y;
}

//! ld_pen_up - Lift the pen and start drawing a new line
//! \param [in|out] self - The <line_drawer> structure used to hold data about this line drawing module instance.
//! \param [in] x - The x coordinate of the last point of the existing line (or GSL_NAN if no point)
//! \param [in] y - The y coordinate of the last point of the existing line (or GSL_NAN if no point)
//! \param [in] name - The name of the existing line we've just finished
//! \param [in] new_line - Boolean flag indicating whether this is a line with a new name, or another segment of same
//! line

void ld_pen_up(line_drawer *self, const double x, const double y, const char *name, int new_line) {
    if ((gsl_finite(x)) && (!self->penup)) ld_point(self, x, y, name);
    if (!self->penup) {
        cairo_stroke(self->s->cairo_draw);
    }
    self->penup = 1;
    self->x_path_end = self->y_path_end = GSL_NAN;
    if (new_line) { self->xold = self->yold = GSL_NAN; }
}

//! ld_close - Shut down this line drawing module instance. Finish any lines we've not finished drawing to canvas yet.
//! \param [in|out] self - The <line_drawer> structure used to hold data about this line drawing module instance.

void ld_close(line_drawer *self) {
    ld_pen_up(self, GSL_NAN, GSL_NAN, "", 1);
}

//! ld_wrap_shift - Some projections wrap around, so that a path which crosses the line where the projection wraps
//! jumps by 360 degrees across the plot. Work out whether a step along a path from (x0, y0) to (x1, y1) has wrapped
//! around in this way, and if so, by how much it jumped.
//! \param [in] s - A <chart_config> structure defining the properties of the star chart to be drawn.
//! \param [in] x0 - The x coordinate (plot coordinates) of the start of the step
//! \param [in] y0 - The y coordinate (plot coordinates) of the start of the step
//! \param [in] x1 - The x coordinate (plot coordinates) of the end of the step
//! \param [in] y1 - The y coordinate (plot coordinates) of the end of the step
//! \param [out] shift_x - The jump in x caused by wrapping around (plot coordinates), or zero if no wrap
//! \param [out] shift_y - The jump in y caused by wrapping around (plot coordinates), or zero if no wrap

static void ld_wrap_shift(const chart_config *s, const double x0, const double y0, const double x1, const double y1,
                          double *shift_x, double *shift_y) {
    const double wrap_period = 2 * M_PI;
    const double dx = x1 - x0;
    const double dy = y1 - y0;

    *shift_x = *shift_y = 0;
    if ((!gsl_finite(dx)) || (!gsl_finite(dy))) return;

    if ((s->projection == SW_PROJECTION_FLAT) || (s->projection == SW_PROJECTION_PETERS)) {
        // These projections wrap around in longitude, at 180 degrees from the centre of the chart. The plot is then
        // rotated by the position angle, so the jump is along the rotated longitude axis. Any step of more than 180
        // degrees in longitude must have wrapped around.
        const double pa = s->position_angle * M_PI / 180.;
        const double d_longitude = dx * cos(pa) + dy * sin(pa);
        const double wraps = round(d_longitude / wrap_period);
        *shift_x = wraps * wrap_period * cos(pa);
        *shift_y = wraps * wrap_period * sin(pa);
    } else if (s->projection == SW_PROJECTION_MULTILATITUDE) {
        // This projection wraps around independently in both x and y, and is not rotated
        *shift_x = round(dx / wrap_period) * wrap_period;
        *shift_y = round(dy / wrap_period) * wrap_period;
    }
}

//! ld_point - Add a point to a line we're drawing
//! \param [in|out] self - The <line_drawer> structure used to hold data about this line drawing module instance.
//! \param [in] x - The x coordinate (plot coordinates) of the point to move to
//! \param [in] y - The y coordinate (plot coordinates) of the point to move to
//! \param [in] name - The text label associated with the line we're drawing

void ld_point(line_drawer *self, const double x, const double y, const char *name) {
    int Nitems = 0;
    double xp[4], yp[4];

    // Check whether this step has wrapped around the edge of the projection. This must be checked regardless of
    // whether either point lies within the plot area, since points often lie exactly on its edge.
    double shift_x, shift_y;
    ld_wrap_shift(self->s, self->xold, self->yold, x, y, &shift_x, &shift_y);

    if ((shift_x != 0) || (shift_y != 0)) {
        // Draw a line from the previous point towards the new point, continuing beyond the edge of the plot
        xp[0] = x - shift_x;
        yp[0] = y - shift_y;

        // Lift the pen
        xp[1] = yp[1] = GSL_NAN;

        // Start a new line from the previous point, beyond the opposite edge of the plot, to the new point
        xp[2] = self->xold + shift_x;
        yp[2] = self->yold + shift_y;
        xp[3] = x;
        yp[3] = y;
        Nitems = 4;
    } else {
        xp[0] = x;
        yp[0] = y;
        Nitems = 1;
    }
    for (int i = 0; i < Nitems; i++) {
        if (!gsl_finite(xp[i])) ld_pen_up(self, GSL_NAN, GSL_NAN, NULL, 1);
        else ld_point_plot(self, xp[i], yp[i], name);
    }
}

//! ld_plot_crossing_line - Draw a line segment whose ends both lie outside the plot area, if part of it crosses the
//! plot area.
//! \param [in|out] self - Line drawer structure
//! \param [in] x0 - The x position of the start of the line segment
//! \param [in] y0 - The y position of the start of the line segment
//! \param [in] x1 - The x position of the end of the line segment
//! \param [in] y1 - The y position of the end of the line segment

static void ld_plot_crossing_line(line_drawer *self, const double x0, const double y0,
                                  const double x1, const double y1) {
    if ((!gsl_finite(x0)) || (!gsl_finite(y0)) || (!gsl_finite(x1)) || (!gsl_finite(y1))) return;

    // For each edge of the plot area, <q> is the distance of the start of the line inside that edge, and <p> is the
    // rate at which the line moves outwards across it
    const double p[4] = {x0 - x1, x1 - x0, y0 - y1, y1 - y0};
    const double q[4] = {x0 - self->xmin, self->xmax - x0, y0 - self->ymin, self->ymax - y0};

    // The range of the parameter t along the line (0 at the start; 1 at the end) which lies inside the plot area
    double t0 = 0, t1 = 1;

    for (int i = 0; i < 4; i++) {
        if (p[i] == 0) {
            // Line runs parallel to this edge; reject it if it lies outside
            if (q[i] <= 0) return;
        } else if (p[i] < 0) {
            t0 = gsl_max(t0, q[i] / p[i]);
        } else {
            t1 = gsl_min(t1, q[i] / p[i]);
        }
    }

    // Line does not cross the plot area
    if (t0 >= t1) return;

    // Some projections (e.g. stereographic) show points on the far side of the sky a very long way off the edge of the
    // chart. Two such points may be neighbours on the sky, and yet be projected off opposite edges of the chart. The
    // path between them does not cross the chart, so check that the line we are about to draw passes between the two
    // points on the sky, and does not take a long detour via the area shown on the chart.
    double ra0, dec0, ra1, dec1, ra_mid, dec_mid;
    const double t_mid = (t0 + t1) / 2;
    inv_plane_project(&ra0, &dec0, epoch_j2000, self->s, x0, y0);
    inv_plane_project(&ra1, &dec1, epoch_j2000, self->s, x1, y1);
    inv_plane_project(&ra_mid, &dec_mid, epoch_j2000, self->s, x0 + t_mid * (x1 - x0), y0 + t_mid * (y1 - y0));
    const double direct_distance = angDist_RADec(ra0, dec0, ra1, dec1);
    const double distance_via_chart = (angDist_RADec(ra0, dec0, ra_mid, dec_mid) +
                                       angDist_RADec(ra_mid, dec_mid, ra1, dec1));
    if (!(distance_via_chart <= 1.5 * direct_distance)) return;

    // Draw the part of the line which lies inside the plot area
    ld_path_to(self, x0 + t0 * (x1 - x0), y0 + t0 * (y1 - y0));
    ld_path_to(self, x0 + t1 * (x1 - x0), y0 + t1 * (y1 - y0));
    self->penup = 0;
}

//! ld_point_plot - Internal function to add a point to a line
//! \param [in|out] self - The <line_drawer> structure used to hold data about this line drawing module instance.
//! \param [in] x - The x coordinate (plot coordinates) of the point to move to
//! \param [in] y - The y coordinate (plot coordinates) of the point to move to
//! \param [in] name - The text label associated with the line we're drawing

void ld_point_plot(line_drawer *self, double x, double y, const char *name) {
    if ((x < self->xmax) && (x > self->xmin) && (y < self->ymax) && (y > self->ymin)) {
        if ((gsl_finite(self->xold)) && self->penup) {
            double xo, yo;
            truncate_at_axis(&xo, &yo, self->xold, self->yold, x, y, self->xmin, self->xmax, self->ymax, self->ymin,
                             self->label,
                             self->label_on_x ? self->xlabels : NULL,
                             self->label_on_x ? self->x2labels : NULL,
                             self->label_on_y ? self->ylabels : NULL,
                             self->label_on_y ? self->y2labels : NULL);

            ld_path_to(self, xo, yo);
        }
        ld_path_to(self, x, y);
        self->penup = 0;
    } else {
        if ((gsl_finite(self->xold)) && (!self->penup)) {
            double xo, yo;
            truncate_at_axis(&xo, &yo, self->xold, self->yold, x, y, self->xmin, self->xmax, self->ymax, self->ymin,
                             self->label,
                             self->label_on_x ? self->xlabels : NULL,
                             self->label_on_x ? self->x2labels : NULL,
                             self->label_on_y ? self->ylabels : NULL,
                             self->label_on_y ? self->y2labels : NULL);

            ld_path_to(self, xo, yo);
        } else {
            // Both this point and the previous one are outside the plot area, but the line between them may cross it
            ld_plot_crossing_line(self, self->xold, self->yold, x, y);
        }
        ld_pen_up(self, GSL_NAN, GSL_NAN, NULL, 0);
    }
    self->xold = x;
    self->yold = y;
}
