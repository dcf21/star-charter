// greatCircles.c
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
#include <string.h>
#include <math.h>

#include <gsl/gsl_math.h>

#include "astroGraphics/greatCircles.h"
#include "coreUtils/asciiDouble.h"
#include "coreUtils/errorReport.h"
#include "mathsTools/julianDate.h"
#include "mathsTools/precession.h"
#include "mathsTools/projection.h"
#include "mathsTools/sphericalTrig.h"
#include "settings/chart_config.h"
#include "vectorGraphics/lineDraw.h"
#include "vectorGraphics/cairo_page.h"
#include "vectorGraphics/label_arranger.h"

//! The number of samples along the length of a great circle to be plotted across the sky
#define N_SAMPLES 720

//! plot_great_circle - Plot a great circle across the sky
//! \param [in] ra0_j2000 - The right ascension of the pole that the great circle lies perpendicular to (J2000; degrees)
//! \param [in] dec0_j2000 - The declination of the pole that the great circle lies perpendicular to (J2000; degrees)
//! \param [in] s - A <chart_config> structure defining the properties of the star chart to be drawn.
//! \param [in|out] ld - A <line_drawer> structure used to draw lines on a cairo surface.
//! \param [in|out] page - A <cairo_page> structure defining the cairo drawing context.
//! \param [in] n_labels - The number of text labels to place along the length of the great circle.
//! \param [in] labels - An array of <gc_label> structures defining the labels to draw.
//! \param [in] colour - The colour to use to paint the great circle.

void plot_great_circle(const double ra0_j2000, const double dec0_j2000, chart_config *s, line_drawer *ld,
                       cairo_page *page, const int n_labels, const gc_label *labels, const colour colour) {
    const double ra0_j2000_rad = ra0_j2000 * M_PI / 180;
    const double dec0_j2000_rad = dec0_j2000 * M_PI / 180;
    ld_pen_up(ld, GSL_NAN, GSL_NAN, NULL, 1);
    for (int i = 0; i <= N_SAMPLES; i++) {
        const double l = 2 * M_PI * ((double) i) / N_SAMPLES;
        double a[3] = {cos(l), sin(l), 0.};
        double x, y;

        rotate_xz(a, a, dec0_j2000_rad - (M_PI / 2));
        rotate_xy(a, a, ra0_j2000_rad);

        const double dec = asin(a[2]); // J2000; radians
        const double ra = atan2(a[1], a[0]); // J2000; radians
        plane_project(&x, &y, s, ra, dec, epoch_j2000, 0);
        ld_point(ld, x, y, NULL);
    }
    ld_pen_up(ld, GSL_NAN, GSL_NAN, NULL, 1);

    if (n_labels)
        for (int i = 0; i < n_labels; i++) {
            const double l = 2 * M_PI * (labels[i].xpos) / 360;
            double a[3] = {cos(l), sin(l), 0.};
            double x, y;

            rotate_xz(a, a, dec0_j2000_rad - (M_PI / 2));
            rotate_xy(a, a, ra0_j2000_rad);

            const double dec = asin(a[2]); // J2000; radians
            const double ra = atan2(a[1], a[0]); // J2000; radians
            plane_project(&x, &y, s, ra, dec, epoch_j2000, 0);
            ld_point(ld, x, y + 0.035, NULL);
            ld_point(ld, x, y - 0.035, NULL);
            ld_pen_up(ld, GSL_NAN, GSL_NAN, NULL, 1);

            chart_label_buffer(page, s, colour, labels[i].label,
                               &(label_position)
                               {x, y + 0.045, 0, 0, 0, 0, -1},
                               1,
                               0, 1, 2.0, 1, 0, 0, 0, 1, 1);
        }
}

//! plot_equator - Draw a line along the celestial equator
//! \param [in] s - A <chart_config> structure defining the properties of the star chart to be drawn.
//! \param [in|out] ld - A <line_drawer> structure used to draw lines on a cairo surface.
//! \param [in|out] page - A <cairo_page> structure defining the cairo drawing context.

void plot_equator(chart_config *s, line_drawer *ld, cairo_page *page) {
    // Find the coordinates of the north celestial pole (at epoch <s->ra_dec_epoch>) in J2000 coordinates
    double ra_j2000, dec_j2000; // Radians; J2000
    ra_dec_switch_epoch(s->ra_dec_epoch, epoch_j2000, 0, M_PI / 2, &ra_j2000, &dec_j2000);

    // Set dash style
    if (s->great_circle_dotted) {
        // Set dashed line style
        const double dash_style[1] = {0.5 * s->mm};
        cairo_set_dash(s->cairo_draw, dash_style, 1, 0);
    }

    // Set line colour
    ld_pen_up(ld, GSL_NAN, GSL_NAN, NULL, 1);
    cairo_set_source_rgba(s->cairo_draw,
                          s->equator_col.red, s->equator_col.grn, s->equator_col.blu,
                          s->equator_col.alpha);
    cairo_set_line_width(s->cairo_draw, s->great_circle_line_width * s->line_width_base);

    plot_great_circle(ra_j2000 / M_PI * 180, dec_j2000 / M_PI * 180, s, ld, page, 0, NULL, s->equator_col);

    // Unset dashed line style
    cairo_set_dash(s->cairo_draw, NULL, 0, 0);
}

//! plot_galactic_plane - Draw a line along the plane of the Milky Way
//! \param [in] s - A <chart_config> structure defining the properties of the star chart to be drawn.
//! \param [in|out] ld - A <line_drawer> structure used to draw lines on a cairo surface.
//! \param [in|out] page - A <cairo_page> structure defining the cairo drawing context.

void plot_galactic_plane(chart_config *s, line_drawer *ld, cairo_page *page) {
    // Set dash style
    if (s->great_circle_dotted) {
        // Set dashed line style
        const double dash_style[1] = {0.5 * s->mm};
        cairo_set_dash(s->cairo_draw, dash_style, 1, 0);
    }

    // Set line colour
    ld_pen_up(ld, GSL_NAN, GSL_NAN, NULL, 1);
    cairo_set_source_rgba(s->cairo_draw,
                          s->galactic_plane_col.red, s->galactic_plane_col.grn, s->galactic_plane_col.blu,
                          s->galactic_plane_col.alpha);
    cairo_set_line_width(s->cairo_draw, s->great_circle_line_width * s->line_width_base);

    const double ra_pole_j2000 = (12. + 51. / 60 + 26.282 / 3600.) / 24. * 360.; // Degrees J2000
    const double dec_pole_j2000 = (27. + 7.0 / 60. + 42.01 / 3600.); // Degrees J2000
    plot_great_circle(ra_pole_j2000, dec_pole_j2000, s, ld, page, 0, NULL, s->galaxy_col);

    // Unset dashed line style
    cairo_set_dash(s->cairo_draw, NULL, 0, 0);
}

//! plot_ecliptic - Draw a line along the ecliptic (i.e. the zodiac; the path the Sun follows across the sky)
//! \param [in] s - A <chart_config> structure defining the properties of the star chart to be drawn.
//! \param [in|out] ld - A <line_drawer> structure used to draw lines on a cairo surface.
//! \param [in|out] page - A <cairo_page> structure defining the cairo drawing context.

void plot_ecliptic(chart_config *s, line_drawer *ld, cairo_page *page) {
    // Set dash style
    if (s->great_circle_dotted) {
        // Set dashed line style
        const double dash_style[1] = {0.5 * s->mm};
        cairo_set_dash(s->cairo_draw, dash_style, 1, 0);
    }

    // Inclination of the ecliptic
    const double epsilon = inclination_ecliptic(s->ra_dec_epoch); // degrees
    const double epsilon_rad = epsilon * M_PI / 180;

    // Work out Sun's ecliptic longitude on 1 Jan in the year of the displayed date
    const double displayed_jd = s->julian_date_utc;
    double lng_offset;
    {
        char err_text[LSTR_LENGTH];
        int year, month, day, hour, minute, status = 0;
        double sec;
        inv_julian_day(displayed_jd, &year, &month, &day, &hour, &minute, &sec, &status, err_text);
        const double jd_new_year = julian_day(year, 1, 1, 0, 0, 0, &status, err_text);

        // Position of the Sun at New Year
        double ra_sun_j2000_hr, dec_sun_j2000_deg;
        sun_pos_approx(jd_new_year, &ra_sun_j2000_hr, &dec_sun_j2000_deg);

        const double ra_sun_j2000_rad = ra_sun_j2000_hr / 12. * M_PI;
        const double dec_sun_j2000_rad = dec_sun_j2000_deg / 180. * M_PI;

        // Cartesian equatorial coordinates, J2000
        const double x_j2000 = cos(ra_sun_j2000_rad) * cos(dec_sun_j2000_rad);
        const double y_j2000 = sin(ra_sun_j2000_rad) * cos(dec_sun_j2000_rad);
        const double z_j2000 = sin(dec_sun_j2000_rad);

        // Cartesian ecliptic coordinates
        const double x_ecl = x_j2000;
        const double y_ecl = y_j2000 * cos(-epsilon_rad) - z_j2000 * sin(-epsilon_rad);
        //const double z_ecl = y_j2000 * sin(-epsilon_rad) + z_j2000 * cos(-epsilon_rad);

        // Ecliptic longitude; degrees
        const double lng_1jan = fmod(atan2(y_ecl, x_ecl) * 180 / M_PI + 720., 360);

        lng_offset = lng_1jan + 90;
    }

    // Position month labels along the ecliptic
    const gc_label labels[12] = {
        {"Jan", fmod(lng_offset, 360.)},
        {"Feb", fmod(lng_offset + 30.554415, 360.)},
        {"Mar", fmod(lng_offset + 58.151951, 360.)},
        {"Apr", fmod(lng_offset + 88.706366, 360.)},
        {"May", fmod(lng_offset + 118.27515, 360.)},
        {"Jun", fmod(lng_offset + 148.82957, 360.)},
        {"Jul", fmod(lng_offset + 178.39836, 360.)},
        {"Aug", fmod(lng_offset + 208.95277, 360.)},
        {"Sep", fmod(lng_offset + 239.50719, 360.)},
        {"Oct", fmod(lng_offset + 269.07598, 360.)},
        {"Nov", fmod(lng_offset + 299.63039, 360.)},
        {"Dec", fmod(lng_offset + 329.19918, 360.)}
    };

    // Set line colour
    ld_pen_up(ld, GSL_NAN, GSL_NAN, NULL, 1);
    cairo_set_source_rgba(s->cairo_draw,
                          s->ecliptic_col.red, s->ecliptic_col.grn, s->ecliptic_col.blu,
                          s->ecliptic_col.alpha);
    cairo_set_line_width(s->cairo_draw, s->great_circle_line_width * s->line_width_base);

    // Plot path of the ecliptic
    const double ra_pole_j2000 = 18. / 24. * 360.; // Degrees J2000
    const double dec_pole_j2000 = 90. - epsilon; // Degrees J2000
    plot_great_circle(ra_pole_j2000, dec_pole_j2000, s, ld, page, s->label_ecliptic ? 12 : 0, labels, s->ecliptic_col);

    // Unset dashed line style
    cairo_set_dash(s->cairo_draw, NULL, 0, 0);
}

//! draw_great_circle_key - Draw a legend below the star chart indicating the colours of the lines representing great
//! circles.
//! \param [in] s - A <chart_config> structure defining the properties of the star chart to be drawn.
//! \param [in] legend_y_pos - The vertical pixel position of the top of the next legend to go under the star chart.

double draw_great_circle_key(const chart_config *s, const double legend_y_pos) {
    const int N = (s->plot_equator != 0) + (s->plot_ecliptic != 0) + (s->plot_galactic_plane != 0);
    const double w_left = 0.4; // The left margin
    const double w_item = 4.2 * s->font_size; // The width of each legend item (cm)

    // The top (y0) and bottom (y1) of the legend
    const double y0 = legend_y_pos;
    const double y1 = y0 - 0.4;

    // The horizontal position of the centre of the legend
    const double x1 = s->canvas_offset_x + (s->width - s->legend_right_column_width) / 2;

    // The width of the legend
    const double xw = w_left * 1.5 + w_item * N;
    const double size = 0.6;

    // The left edge of the legend
    double x = x1 - xw / 2;
    cairo_text_extents_t extents;

    // Set line width
    cairo_set_font_size(s->cairo_draw, 3.6 * s->mm * s->font_size);
    cairo_set_line_width(s->cairo_draw, 2.5 * s->line_width_base);

    // Set dash style
    if (s->great_circle_dotted) {
        // Set dashed line style
        const double dash_style[1] = {0.5 * s->mm};
        cairo_set_dash(s->cairo_draw, dash_style, 1, 0);
    }

    x += w_left;

    // Reset font weight
    cairo_select_font_face(s->cairo_draw, s->font_family, CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_NORMAL);

    // Draw item on legend showing the colour of the equator
    if (s->plot_equator != 0) {
        const char *label = "The Equator";

        // Draw a line in the right colour
        cairo_set_source_rgba(s->cairo_draw,
                              s->equator_col.red, s->equator_col.grn, s->equator_col.blu,
                              s->equator_col.alpha);
        cairo_new_path(s->cairo_draw);
        cairo_move_to(s->cairo_draw, x * s->cm, y1 * s->cm);
        cairo_line_to(s->cairo_draw, (x + size) * s->cm, y1 * s->cm);
        cairo_stroke(s->cairo_draw);

        // Write a text label next to it
        cairo_set_source_rgb(s->cairo_draw, 0, 0, 0);
        cairo_text_extents(s->cairo_draw, label, &extents);
        cairo_move_to(s->cairo_draw,
                      (x + 0.1 + size * 1.25) * s->cm - extents.x_bearing,
                      y1 * s->cm - extents.height / 2 - extents.y_bearing
        );
        cairo_show_text(s->cairo_draw, label);

        // Advance horizontally to draw the next item in the legend
        x += w_item;
    }

    // Draw item on legend showing the colour of the ecliptic
    if (s->plot_ecliptic != 0) {
        const char *label = "Ecliptic Plane";

        // Draw a line in the right colour
        cairo_set_source_rgba(s->cairo_draw,
                              s->ecliptic_col.red, s->ecliptic_col.grn, s->ecliptic_col.blu,
                              s->ecliptic_col.alpha);
        cairo_new_path(s->cairo_draw);
        cairo_move_to(s->cairo_draw, x * s->cm, y1 * s->cm);
        cairo_line_to(s->cairo_draw, (x + size) * s->cm, y1 * s->cm);
        cairo_stroke(s->cairo_draw);

        // Write a text label next to it
        cairo_set_source_rgb(s->cairo_draw, 0, 0, 0);
        cairo_text_extents(s->cairo_draw, label, &extents);
        cairo_move_to(s->cairo_draw,
                      (x + 0.1 + size * 1.25) * s->cm - extents.x_bearing,
                      y1 * s->cm - extents.height / 2 - extents.y_bearing
        );
        cairo_show_text(s->cairo_draw, label);

        // Advance horizontally to draw the next item in the legend
        x += w_item;
    }

    // Draw item on legend showing the colour of the galactic plane
    if (s->plot_galactic_plane != 0) {
        const char *label = "Galactic Plane";

        // Draw a line in the right colour
        cairo_set_source_rgba(s->cairo_draw,
                              s->galactic_plane_col.red, s->galactic_plane_col.grn, s->galactic_plane_col.blu,
                              s->galactic_plane_col.alpha);
        cairo_new_path(s->cairo_draw);
        cairo_move_to(s->cairo_draw, x * s->cm, y1 * s->cm);
        cairo_line_to(s->cairo_draw, (x + size) * s->cm, y1 * s->cm);
        cairo_stroke(s->cairo_draw);

        // Write a text label next to it
        cairo_set_source_rgb(s->cairo_draw, 0, 0, 0);
        cairo_text_extents(s->cairo_draw, label, &extents);
        cairo_move_to(s->cairo_draw,
                      (x + 0.1 + size * 1.25) * s->cm - extents.x_bearing,
                      y1 * s->cm - extents.height / 2 - extents.y_bearing
        );
        cairo_show_text(s->cairo_draw, label);

        // Advance horizontally to draw the next item in the legend
        //x += w_item;
    }

    // Unset dashed line style
    cairo_set_dash(s->cairo_draw, NULL, 0, 0);

    const double new_bottom_to_legend_items = y0 + 1.0;
    return new_bottom_to_legend_items;
}
