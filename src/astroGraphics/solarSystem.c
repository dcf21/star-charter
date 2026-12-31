// solarSystem.c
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

#include "astroGraphics/ephemeris.h"
#include "astroGraphics/scaleBars.h"
#include "astroGraphics/stars.h"
#include "coreUtils/asciiDouble.h"
#include "coreUtils/errorReport.h"
#include "ephemCalc/jpl.h"
#include "mathsTools/julianDate.h"
#include "mathsTools/projection.h"
#include "mathsTools/sphericalTrig.h"
#include "settings/chart_config.h"
#include "vectorGraphics/cairo_page.h"
#include "vectorGraphics/label_arranger.h"

//! solar_system_write_ephemeris_definitions - Write the ephemeris requests for the positions of each solar system
//! object we are to show.
//! \param [in] solar_system_ids - The list of the ID strings of the solar system bodies to show (e.g. `P1` for
//! Mercury).
//! \param [in] julian_date - Julian date for which we are plotting the positions of solar system objects (TT).
//! \param [in] object_count - The final number of solar system objects we are to display.
//! \param [in] ephemeris_definitions_out - Array into which we write the definition strings.

void solar_system_write_ephemeris_definitions(const char (*solar_system_ids)[N_TRACES_MAX][FNAME_LENGTH],
                                              const double julian_date, const int object_count,
                                              char (*ephemeris_definitions_out)[N_TRACES_MAX][FNAME_LENGTH]) {
    const double jd_tt = julian_date;

    for (int i = 0; i < object_count; i++) {
        snprintf((*ephemeris_definitions_out)[i], FNAME_LENGTH, "%s,%.6f,%.6f,%.6f",
                 (*solar_system_ids)[i], jd_tt, jd_tt + 0.1, 0.5);
        (*ephemeris_definitions_out)[i][FNAME_LENGTH - 1] = '\0';
    }
}

//! draw_solar_system_object - Draw a single solar system object onto the chart.
//! \param [in] s - A <chart_config> structure defining the properties of the star chart to be drawn.
//! \param [in] page - A <cairo_page> structure defining the cairo drawing context.
//! \param [in] object_colour - The colour to use when drawing the object.
//! \param [in] label_colour - The colour to use when labelling the object.
//! \param [in] mag - Magnitude of this object
//! \param [in] x - Tangent-plane coordinates of this object (radians)
//! \param [in] y - Tangent-plane coordinates of this object (radians)
//! \param [in] is_comet - Boolean flag indicating whether to draw a cometary tail on this object
//! \param [in] sun_pa - Position angle of the Sun relative to this object; radians. Used to draw a tail, if shown.
//! \param [in] label - Text label to place next to this object
//! \param [in] priority_in - Optional priority for labelling this object; if NULL then a default value is used
//! \param [in] must_display - Boolean indicating whether the label for this object must be displayed
//! \param [in] must_highlight - Boolean indicating whether to highlight this object by drawing it as a sparkle
//! \param [in] label_size - Relative font size to use for this object's label (1 = normal size)
//! \param [in] label_bold - Boolean indicating whether to render this object's label in bold
//! \param [in] possible_positions_in_count - Optional list of possible positions for labelling this object; if NULL
//! then a default set of positions are computed
//! \param [in] possible_positions_in - Optional list of possible positions for labelling this object; if NULL then a
//! default set of positions are computed

void draw_solar_system_object(chart_config *s, cairo_page *page, const colour object_colour, const colour label_colour,
                              const double mag, const double x, const double y, const int is_comet, const double sun_pa,
                              const char *label, const double *priority_in,
                              const int must_display, const int must_highlight,
                              const double label_size, const int label_bold,
                              const int *possible_positions_in_count, const label_position *possible_positions_in) {
    // Convert tangent-plane coordinates into cairo pixel coordinates
    double x_canvas, y_canvas;
    fetch_canvas_coordinates(&x_canvas, &y_canvas, x, y, s);

    // Calculate the radius of this object on tha canvas, following the same magnitude scheme as for stars
    const double mag_reference = (mag < s->mag_max) ? (s->mag_max) : mag;
    const double size = get_star_size(s, mag_reference);

    // Calculate the radius of this object on tha canvas
    const double size_cairo = size * s->dpi;

    // Convert <sun_pa> from equatorial coordinates to page coordinates
    const double sun_pa_page = s->position_angle * M_PI / 180 + sun_pa;

    // Draw a tail if this is a comet
    if (is_comet) {
        const double fw = 15. * M_PI / 180; // half-width of comet's tail; radians
        const double tail_length = 8; // tail length, in units of the nucleus size

        // For simplicity, put centre of nucleus at (0,0), and scale coordinates by the nucleus size
        cairo_save(s->cairo_draw);
        cairo_translate(s->cairo_draw, x_canvas, y_canvas);
        cairo_scale(s->cairo_draw, size_cairo, size_cairo);

        // Create a radial pattern with fading opacity
        cairo_pattern_t *p = cairo_pattern_create_radial(0, 0, 0, 0, 0, tail_length);

        const int stop_count = 10;
        for (int i = 0; i < stop_count; i++) {
            const double pos = ((double) i) / stop_count;
            const double alpha = pow(1. - pos, 1.2);
            cairo_pattern_add_color_stop_rgba(p, pos,
                                              object_colour.red, object_colour.grn, object_colour.blu,
                                              alpha);
        }

        // Paint the comet's tail
        cairo_set_source(s->cairo_draw, p);
        cairo_new_path(s->cairo_draw);
        cairo_move_to(s->cairo_draw,
                      sin(sun_pa_page + M_PI / 2),
                      cos(sun_pa_page + M_PI / 2));
        cairo_line_to(s->cairo_draw,
                      sin(sun_pa_page - M_PI / 2),
                      cos(sun_pa_page - M_PI / 2));
        cairo_line_to(s->cairo_draw,
                      tail_length * sin(sun_pa_page - fw),
                      tail_length * cos(sun_pa_page - fw));
        cairo_line_to(s->cairo_draw,
                      tail_length * sin(sun_pa_page + fw),
                      tail_length * cos(sun_pa_page + fw));
        cairo_close_path(s->cairo_draw);
        cairo_fill(s->cairo_draw);

        // Free the pattern we used
        cairo_restore(s->cairo_draw);
        cairo_pattern_destroy(p);
    }

    // Radius of the area around this object where text labels may not be placed
    double exclusion_radius = size_cairo; // Cairo pixels

    // Draw a circular splodge on the star chart, or a sparkle if it is highlighted
    cairo_set_source_rgba(s->cairo_draw, object_colour.red, object_colour.grn, object_colour.blu, object_colour.alpha);
    cairo_new_path(s->cairo_draw);

    if (must_highlight) {
        exclusion_radius = draw_object_highlight(s->cairo_draw, x_canvas, y_canvas, size_cairo);
        cairo_fill(s->cairo_draw);
    } else if (!is_comet) {
        cairo_arc(s->cairo_draw, x_canvas, y_canvas, size_cairo, 0, 2 * M_PI);
        cairo_fill_preserve(s->cairo_draw);
        cairo_set_source_rgb(s->cairo_draw, 0, 0, 0);
        cairo_set_line_width(s->cairo_draw, 0.36 * s->line_width_base);
        cairo_stroke(s->cairo_draw);
    } else {
        cairo_arc(s->cairo_draw, x_canvas, y_canvas, size_cairo, 0, 2 * M_PI);
        cairo_fill(s->cairo_draw);
        cairo_set_source_rgb(s->cairo_draw, 0, 0, 0);
        cairo_set_line_width(s->cairo_draw, 0.36 * s->line_width_base);
        cairo_new_path(s->cairo_draw);
        cairo_arc(s->cairo_draw, x_canvas, y_canvas, size_cairo,
                  M_PI - sun_pa_page, -sun_pa_page);
        cairo_stroke(s->cairo_draw);
    }

    // Don't allow text labels to be placed over this object
    {
        double x_exclusion_0, y_exclusion_0;
        double x_exclusion_1, y_exclusion_1;
        fetch_graph_coordinates(x_canvas - exclusion_radius, y_canvas - exclusion_radius,
                                &x_exclusion_0, &y_exclusion_0, s);
        fetch_graph_coordinates(x_canvas + exclusion_radius, y_canvas + exclusion_radius,
                                &x_exclusion_1, &y_exclusion_1, s);
        chart_add_label_exclusion(page, s,
                                  x_exclusion_0, x_exclusion_1,
                                  y_exclusion_0, y_exclusion_1);
    }

    // How far should we move this label to the side of the planet, to avoid writing text on top of the planet?
    const double horizontal_offset = exclusion_radius + 0.075 * s->cm;

    // Calculate priority for this label
    double priority;

    if (priority_in != NULL) {
        priority = *priority_in;
    } else {
        priority = 0;
    }

    // Default possible positions for this label
    label_position possible_positions_default[MAX_POINT_LABEL_POSITIONS];
    const int possible_positions_default_count = chart_label_point_positions(
        possible_positions_default, page, s, x, y, horizontal_offset);

    // Create a list of possible positions for labels for this object
    const label_position *possible_positions = NULL;
    int possible_positions_count = 0;

    if (possible_positions_in != NULL) {
        possible_positions = possible_positions_in;
        possible_positions_count = *possible_positions_in_count;
    } else {
        possible_positions = possible_positions_default;
        possible_positions_count = possible_positions_default_count;
    }

    // If this is a comet, penalise label positions on the same side as its tail, where the label would be written
    // over the tail. The penalty is largest for positions directly along the tail, and falls to zero for positions
    // perpendicular to it. Its maximum is larger than the penalty for the outer ring of positions around an object
    // (see <chart_label_point_positions>), so a label moves further from the comet rather than onto its tail.
    label_position possible_positions_comet[MAX_POINT_LABEL_POSITIONS];
    if (is_comet && (possible_positions_count <= MAX_POINT_LABEL_POSITIONS)) {
        const double tail_side_penalty = 3;

        // Direction of the tail on the canvas, as drawn above
        const double tail_dx = sin(sun_pa_page);
        const double tail_dy = cos(sun_pa_page);

        for (int i = 0; i < possible_positions_count; i++) {
            possible_positions_comet[i] = possible_positions[i];

            // Direction from the comet to this label position, on the canvas
            double x_label_canvas, y_label_canvas;
            fetch_canvas_coordinates(&x_label_canvas, &y_label_canvas,
                                     possible_positions[i].x, possible_positions[i].y, s);
            const double dx = x_label_canvas + possible_positions[i].offset_x - x_canvas;
            const double dy = y_label_canvas + possible_positions[i].offset_y - y_canvas;
            const double distance = hypot(dx, dy);
            if (distance <= 0) continue;

            // Cosine of the angle between the tail and the direction of this label position
            const double alignment = (dx * tail_dx + dy * tail_dy) / distance;
            if (alignment > 0) possible_positions_comet[i].penalty += tail_side_penalty * alignment;
        }
        possible_positions = possible_positions_comet;
    }


    // Label this solar system object
    chart_label_buffer(page, s, label_colour, label,
                       possible_positions, possible_positions_count,
                       0, 0, 1.4 * s->label_font_size_scaling * label_size,
                       label_bold, 0, 0, priority, must_display, 1);
}

// Physical constants used to calculate the size of the Earth's shadow
#define AU_KM 149597870.7 // km
#define EARTH_EQUATORIAL_RADIUS_KM 6378.137 // km
#define SUN_RADIUS_KM 696000. // km; corresponds to a semi-diameter of 959.63 arcsec at 1 AU
#define MOON_RADIUS_KM 1737.4 // km

// The Earth's radius is enlarged by this factor to account for its atmosphere, when calculating the sizes of the
// Earth's umbra and penumbra. This is Danjon's method, as used in NASA's lunar eclipse predictions.
#define EARTH_SHADOW_ENLARGEMENT 1.01

//! A structure describing the Earth's shadow, as it falls on the Moon. Angular quantities are measured from the
//! centre of the Earth, and lengths are expressed in units of the Moon's angular radius.
typedef struct earth_shadow {
    double offset; // Angular separation of the centre of the shadow from the centre of the Moon (Moon radii)
    double pa; // Position angle of the centre of the shadow, as seen from the centre of the Moon (radians; J2000)
    double umbra_radius; // Angular radius of the umbra (Moon radii)
    double penumbra_radius; // Angular radius of the penumbra (Moon radii)
    double earth_radius_from_moon; // Angular radius of the Earth (with atmosphere) as seen from the Moon (Moon radii)
    double sun_radius_from_moon; // Angular radius of the Sun as seen from the Moon (Moon radii)
} earth_shadow;

//! unit_vector_to_ra_dec - Convert a Cartesian vector in the ICRF into (RA, Dec).
//! \param [in] v - The vector to convert
//! \param [out] ra - Right ascension (radians)
//! \param [out] dec - Declination (radians)

static void unit_vector_to_ra_dec(const double *v, double *ra, double *dec) {
    const double mag = gsl_hypot3(v[0], v[1], v[2]);
    *ra = atan2(v[1], v[0]);
    *dec = asin(v[2] / mag);
}

//! earth_shadow_geometry - Calculate the geometry of the Earth's shadow, as it falls at the distance of the Moon.
//! The shadow's axis is the anti-direction of the Sun's apparent position, as seen from the Earth's centre. The
//! Moon's position is its instantaneous geometric position relative to the Earth (for an object moving with the
//! Earth, light travel time and aberration cancel). The shadow is a feature on the Moon's surface, so its position
//! relative to the Moon's disc is unaffected by the aberration of the light we receive from the Moon. The radii of the
//! umbra and penumbra are calculated using Danjon's method.
//! \param [in] jd_tt - The Julian date at which to calculate the shadow (TT)
//! \param [out] out - The geometry of the Earth's shadow

static void earth_shadow_geometry(const double jd_tt, earth_shadow *out) {
    // Ratio of the Moon's mass to the combined mass of the Earth and Moon (from DE405; see <jpl.c>)
    const double earth_mass = 0.8887692390113509e-9;
    const double moon_mass = 0.1093189565989898e-10;
    const double moon_earth_mass_ratio = moon_mass / (moon_mass + earth_mass);

    // Position of the Moon relative to the centre of the Earth (AU; ICRF)
    double moon[3];
    jpl_computeXYZ(9, jd_tt, &moon[0], &moon[1], &moon[2]);

    // Position of the Earth relative to the solar system barycentre (AU; ICRF)
    double emb[3];
    jpl_computeXYZ(2, jd_tt, &emb[0], &emb[1], &emb[2]);
    const double earth[3] = {
        emb[0] - moon_earth_mass_ratio * moon[0],
        emb[1] - moon_earth_mass_ratio * moon[1],
        emb[2] - moon_earth_mass_ratio * moon[2]
    };

    // Apparent position of the Sun, corrected for light travel time and aberration (AU; ICRF). In the Earth's frame of
    // reference, sunlight travels away from the Sun's apparent position, so the axis of the Earth's shadow points
    // away from it. (Equivalently, in the barycentric frame, the shadow at the Moon was cast by the Earth ~1.3 seconds
    // earlier, displacing it from the geometric anti-solar point by the same amount as the Sun's aberration.)
    double sun_x, sun_y, sun_z, sun_ra, sun_dec, sun_mag, sun_phase, sun_ang_size, sun_phy_size, sun_albedo;
    double sun_sun_dist, sun_earth_dist, sun_ang_dist, sun_theta_eso, sun_ecl_lng, sun_ecl_lat, sun_ecl_dist;
    jpl_computeEphemeris(10, jd_tt, &sun_x, &sun_y, &sun_z, &sun_ra, &sun_dec, &sun_mag, &sun_phase, &sun_ang_size,
                         &sun_phy_size, &sun_albedo, &sun_sun_dist, &sun_earth_dist, &sun_ang_dist, &sun_theta_eso,
                         &sun_ecl_lng, &sun_ecl_lat, &sun_ecl_dist, epoch_j2000, 0, 0, 0);

    // Axis of the Earth's shadow, pointing away from the Sun. <jpl_computeEphemeris> returns the Sun's apparent
    // position as an offset from the Earth's position (calculated in the same way as <earth> above).
    const double axis[3] = {earth[0] - sun_x, earth[1] - sun_y, earth[2] - sun_z};

    // Distances of the Sun and Moon from the Earth (km)
    const double sun_distance = gsl_hypot3(axis[0], axis[1], axis[2]) * AU_KM;
    const double moon_distance = gsl_hypot3(moon[0], moon[1], moon[2]) * AU_KM;

    // Angular radii, as seen from the centre of the Earth (radians)
    const double moon_parallax = asin(EARTH_EQUATORIAL_RADIUS_KM / moon_distance);
    const double sun_parallax = asin(EARTH_EQUATORIAL_RADIUS_KM / sun_distance);
    const double sun_semi_diameter = asin(SUN_RADIUS_KM / sun_distance);
    const double moon_semi_diameter = asin(MOON_RADIUS_KM / moon_distance);

    // Danjon's method for the radii of the Earth's umbra and penumbra
    const double umbra_radius = EARTH_SHADOW_ENLARGEMENT * moon_parallax + sun_parallax - sun_semi_diameter;
    const double penumbra_radius = EARTH_SHADOW_ENLARGEMENT * moon_parallax + sun_parallax + sun_semi_diameter;

    // Position of the centre of the shadow relative to the centre of the Moon
    double ra_moon, dec_moon, ra_shadow, dec_shadow;
    unit_vector_to_ra_dec(moon, &ra_moon, &dec_moon);
    unit_vector_to_ra_dec(axis, &ra_shadow, &dec_shadow);

    out->offset = angDist_RADec(ra_moon, dec_moon, ra_shadow, dec_shadow) / moon_semi_diameter;
    out->pa = position_angle(ra_moon, dec_moon, ra_shadow, dec_shadow);
    out->umbra_radius = umbra_radius / moon_semi_diameter;
    out->penumbra_radius = penumbra_radius / moon_semi_diameter;
    out->earth_radius_from_moon = EARTH_SHADOW_ENLARGEMENT * moon_parallax / moon_semi_diameter;
    out->sun_radius_from_moon = sun_semi_diameter / moon_semi_diameter;
}

//! circle_overlap_area - Calculate the area of overlap of two circles.
//! \param [in] r1 - The radius of the first circle
//! \param [in] r2 - The radius of the second circle
//! \param [in] d - The separation of the centres of the two circles
//! \return - The area of overlap

static double circle_overlap_area(const double r1, const double r2, const double d) {
    if (d >= r1 + r2) return 0;
    if (d <= fabs(r1 - r2)) return M_PI * gsl_pow_2(gsl_min(r1, r2));
    const double a1 = r1 * r1 * acos((d * d + r1 * r1 - r2 * r2) / (2 * d * r1));
    const double a2 = r2 * r2 * acos((d * d + r2 * r2 - r1 * r1) / (2 * d * r2));
    const double a3 = 0.5 * sqrt((-d + r1 + r2) * (d + r1 - r2) * (d - r1 + r2) * (d + r1 + r2));
    return a1 + a2 - a3;
}

//! sun_fraction_hidden_in_penumbra - Calculate the fraction of the Sun's disc which is hidden by the Earth, as seen
//! from a point on the Moon which lies at a given distance from the axis of the Earth's shadow.
//! \param [in] shadow - The geometry of the Earth's shadow
//! \param [in] r - The angular distance of the point from the axis of the Earth's shadow, as seen from the centre of
//! the Earth (Moon radii)
//! \return - The fraction of the Sun's disc which is hidden (0-1)

static double sun_fraction_hidden_in_penumbra(const earth_shadow *shadow, const double r) {
    if (r <= shadow->umbra_radius) return 1;
    if (r >= shadow->penumbra_radius) return 0;

    // As seen from the point on the Moon, the separation of the centres of the Sun and Earth increases linearly
    // across the penumbra, from (R_earth - R_sun) at the edge of the umbra, to (R_earth + R_sun) at the edge of the
    // penumbra
    const double r_earth = shadow->earth_radius_from_moon;
    const double r_sun = shadow->sun_radius_from_moon;
    const double s = (r_earth - r_sun) + 2 * r_sun * (r - shadow->umbra_radius) /
                                         (shadow->penumbra_radius - shadow->umbra_radius);
    return circle_overlap_area(r_earth, r_sun, s) / (M_PI * r_sun * r_sun);
}

//! draw_earth_shadow - Calculate where the centre of the Earth's shadow falls on the canvas, and optionally draw the
//! outlines of the umbra and penumbra, or shade the parts of the Moon's disc which lie within the shadow.
//! \param [in] s - A <chart_config> structure defining the properties of the star chart to be drawn.
//! \param [in] x_canvas - The canvas coordinates of the centre of the Moon (cairo units)
//! \param [in] y_canvas - The canvas coordinates of the centre of the Moon (cairo units)
//! \param [in] moon_radius_cairo - The radius of the Moon on the canvas (cairo units)
//! \param [in] ra - Right ascension of the Moon, as drawn (radians; J2000)
//! \param [in] dec - Declination of the Moon, as drawn (radians; J2000)
//! \param [in] julian_date - Julian date at which to draw the shadow (TT)
//! \param [in] draw_outline - If true, draw the outlines of the umbra and penumbra
//! \param [in] draw_shading - If true, shade the parts of the Moon's disc which lie within the shadow

static void draw_earth_shadow(chart_config *s, const double x_canvas, const double y_canvas,
                              const double moon_radius_cairo, const double ra, const double dec,
                              const double julian_date, const int draw_outline, const int draw_shading) {
    // Calculate the geometry of the Earth's shadow
    earth_shadow shadow;
    earth_shadow_geometry(julian_date, &shadow);

    // Report the geometry of the shadow
    if (draw_shading) {
        char buffer[LSTR_LENGTH];
        snprintf(buffer, LSTR_LENGTH,
                 "Earth's shadow at JD %.5f (TT): offset %.4f; umbra radius %.4f; penumbra radius %.4f (Moon "
                 "radii); umbral magnitude %.4f; penumbral magnitude %.4f",
                 julian_date, shadow.offset, shadow.umbra_radius, shadow.penumbra_radius,
                 (shadow.umbra_radius - shadow.offset + 1) / 2, (shadow.penumbra_radius - shadow.offset + 1) / 2);
        stch_log(buffer);
    }

    // Nothing to shade if the Moon is entirely outside the penumbra. We only draw the outlines of the shadow if the
    // Moon is within one penumbral diameter of the shadow, i.e. around the time of a lunar eclipse.
    if (draw_shading && (shadow.offset > shadow.penumbra_radius + 1)) return;
    if (draw_outline && (shadow.offset > 3 * shadow.penumbra_radius + 1)) return;

    // Work out the direction of the centre of the shadow on the canvas, by projecting a point a small angular
    // distance from the Moon at the required position angle. This accounts for the orientation of the chart, and
    // the convergence of meridians away from the centre of the chart.
    const double probe_distance = 0.1 * M_PI / 180; // radians
    double ra_probe, dec_probe;
    inv_position_angle(ra, dec, shadow.pa, probe_distance, &ra_probe, &dec_probe);

    double x_moon, y_moon, x_probe, y_probe;
    plane_project(&x_moon, &y_moon, s, ra, dec, epoch_j2000, 1);
    plane_project(&x_probe, &y_probe, s, ra_probe, dec_probe, epoch_j2000, 1);

    double x_moon_canvas, y_moon_canvas, x_probe_canvas, y_probe_canvas;
    fetch_canvas_coordinates(&x_moon_canvas, &y_moon_canvas, x_moon, y_moon, s);
    fetch_canvas_coordinates(&x_probe_canvas, &y_probe_canvas, x_probe, y_probe, s);

    const double probe_length = hypot(x_probe_canvas - x_moon_canvas, y_probe_canvas - y_moon_canvas);
    if ((!gsl_finite(probe_length)) || (probe_length <= 0)) return;
    const double dir_x = (x_probe_canvas - x_moon_canvas) / probe_length;
    const double dir_y = (y_probe_canvas - y_moon_canvas) / probe_length;

    // Centre of the shadow on the canvas, on the same scale as the drawn Moon
    const double x_shadow = x_canvas + dir_x * shadow.offset * moon_radius_cairo;
    const double y_shadow = y_canvas + dir_y * shadow.offset * moon_radius_cairo;
    const double umbra_radius_cairo = shadow.umbra_radius * moon_radius_cairo;
    const double penumbra_radius_cairo = shadow.penumbra_radius * moon_radius_cairo;

    // Draw outlines of the umbra and penumbra
    if (draw_outline) {
        const colour c = s->solar_system_earth_shadow_outline_col;
        cairo_save(s->cairo_draw);
        cairo_set_source_rgba(s->cairo_draw, c.red, c.grn, c.blu, c.alpha);
        cairo_set_line_width(s->cairo_draw, 0.5 * s->line_width_base);

        cairo_new_path(s->cairo_draw);
        cairo_arc(s->cairo_draw, x_shadow, y_shadow, umbra_radius_cairo, 0, 2 * M_PI);
        cairo_stroke(s->cairo_draw);

        const double dashes[2] = {0.06 * s->cm, 0.06 * s->cm};
        cairo_set_dash(s->cairo_draw, dashes, 2, 0);
        cairo_new_path(s->cairo_draw);
        cairo_arc(s->cairo_draw, x_shadow, y_shadow, penumbra_radius_cairo, 0, 2 * M_PI);
        cairo_stroke(s->cairo_draw);
        cairo_restore(s->cairo_draw);
    }

    // Shade the parts of the Moon's disc within the shadow
    if (draw_shading) {
        cairo_save(s->cairo_draw);

        // Only paint within the Moon's disc
        cairo_new_path(s->cairo_draw);
        cairo_arc(s->cairo_draw, x_canvas, y_canvas, moon_radius_cairo, 0, 2 * M_PI);
        cairo_clip(s->cairo_draw);

        // Darken the penumbra, in proportion to the fraction of the Sun's disc which is hidden by the Earth
        {
            cairo_pattern_t *p = cairo_pattern_create_radial(x_shadow, y_shadow, 0,
                                                             x_shadow, y_shadow, penumbra_radius_cairo);
            const int stop_count = 48;
            const double t_umbra = shadow.umbra_radius / shadow.penumbra_radius;
            for (int i = 0; i <= stop_count; i++) {
                const double t = t_umbra + (1 - t_umbra) * ((double) i) / stop_count;
                const double hidden = sun_fraction_hidden_in_penumbra(&shadow, t * shadow.penumbra_radius);
                const double alpha = s->solar_system_moon_penumbra_darkness * hidden;
                if (i == 0) cairo_pattern_add_color_stop_rgba(p, 0, 0, 0, 0, alpha);
                cairo_pattern_add_color_stop_rgba(p, t, 0, 0, 0, alpha);
            }
            cairo_set_source(s->cairo_draw, p);
            cairo_new_path(s->cairo_draw);
            cairo_arc(s->cairo_draw, x_shadow, y_shadow, penumbra_radius_cairo, 0, 2 * M_PI);
            cairo_fill(s->cairo_draw);
            cairo_pattern_destroy(p);
        }

        // Paint the umbra, darkening towards its centre
        if (shadow.offset < shadow.umbra_radius + 1) {
            const colour c = s->solar_system_moon_umbra_colour;
            cairo_pattern_t *p = cairo_pattern_create_radial(x_shadow, y_shadow, 0,
                                                             x_shadow, y_shadow, umbra_radius_cairo);
            cairo_pattern_add_color_stop_rgba(p, 0, 0.55 * c.red, 0.55 * c.grn, 0.55 * c.blu, c.alpha);
            cairo_pattern_add_color_stop_rgba(p, 1, c.red, c.grn, c.blu, c.alpha);
            cairo_set_source(s->cairo_draw, p);
            cairo_new_path(s->cairo_draw);
            cairo_arc(s->cairo_draw, x_shadow, y_shadow, umbra_radius_cairo, 0, 2 * M_PI);
            cairo_fill(s->cairo_draw);
            cairo_pattern_destroy(p);
        }

        cairo_restore(s->cairo_draw);
    }
}

//! draw_moon - Draw a representation of the Moon's phase onto the chart.
//! \param [in] s - A <chart_config> structure defining the properties of the star chart to be drawn.
//! \param [in] page - A <cairo_page> structure defining the cairo drawing context.
//! \param [in] label_colour - The colour to use when labelling the object.
//! \param [in] x - Tangent-plane coordinates of this object (radians)
//! \param [in] y - Tangent-plane coordinates of this object (radians)
//! \param [in] ra - Right ascension of the Moon (radians; J2000)
//! \param [in] dec - Declination of the Moon (radians; J2000)
//! \param [in] ang_size - Angular size of the Moon (diameter; arcseconds)
//! \param [in] julian_date - Julian date of the chart (TT; used to compute the Moon's phase)
//! \param [in] label - Text label to place next to this object
//! \param [in] must_display - Boolean indicating whether the label for this object must be displayed

void draw_moon(chart_config *s, cairo_page *page, const colour label_colour,
               const double x, const double y, const double ra, const double dec, const double ang_size,
               const double julian_date, const char *label, const int must_display) {
    // Calculate the position of the Sun
    double ra_sun_hr, dec_sun_deg;
    sun_pos_approx(julian_date, &ra_sun_hr, &dec_sun_deg);
    const double ra_sun = ra_sun_hr * M_PI / 12;
    const double dec_sun = dec_sun_deg * M_PI / 180;

    // Calculate Sun-Moon separation
    const double sun_moon_sep = angDist_RADec(ra_sun, dec_sun, ra, dec); // radians

    // Calculate Sun's position angle relative to the Moon
    const double crescent_pa_equatorial = position_angle(ra, dec, ra_sun, dec_sun); // radians
    const double crescent_pa = s->position_angle * M_PI / 180 + crescent_pa_equatorial;

    // Calculate angular size of crescent
    const double crescent_size = sun_moon_sep; // radians

    // Convert tangent-plane coordinates into cairo pixel coordinates
    double x_canvas, y_canvas;
    fetch_canvas_coordinates(&x_canvas, &y_canvas, x, y, s);

    // Calculate scaling of Cairo units per degree on the sky
    const double angle_scaling = cairo_units_per_degree(s);

    // Calculate the radius of this object on tha canvas
    const double size_cairo = (ang_size / 2 / 3600.) * s->solar_system_sun_actual_size_scaling * angle_scaling;

    // If requested, draw the outlines of the Earth's umbra and penumbra, beneath the Moon
    if (s->solar_system_moon_earth_shadow && s->solar_system_earth_shadow_outline) {
        draw_earth_shadow(s, x_canvas, y_canvas, size_cairo, ra, dec, julian_date, 1, 0);
    }

    // Draw a circular splodge on the star chart
    cairo_set_source_rgba(s->cairo_draw, s->solar_system_moon_colour.red, s->solar_system_moon_colour.grn,
                          s->solar_system_moon_colour.blu, s->solar_system_moon_earthshine_intensity);
    cairo_new_path(s->cairo_draw);
    cairo_arc(s->cairo_draw, x_canvas, y_canvas, size_cairo, 0, 2 * M_PI);
    cairo_fill(s->cairo_draw);

    // Trace illuminated portion of the Moon
    cairo_set_source_rgba(s->cairo_draw,
                          s->solar_system_moon_colour.red,
                          s->solar_system_moon_colour.grn,
                          s->solar_system_moon_colour.blu,
                          s->solar_system_moon_colour.alpha);
    cairo_new_path(s->cairo_draw);

    // Trace illuminated edge of Moon
    const int theta_step_count = 100;
    for (int theta_step = 0; theta_step <= theta_step_count; theta_step++) {
        const double theta = theta_step * M_PI / theta_step_count;

        const double x_c = cos(theta);
        const double y_c = sin(theta);

        const double x_pt = x_canvas + size_cairo * (x_c * cos(crescent_pa) - y_c * sin(crescent_pa));
        const double y_pt = y_canvas - size_cairo * (x_c * sin(crescent_pa) + y_c * cos(crescent_pa));
        if (theta == 0) {
            cairo_move_to(s->cairo_draw, x_pt, y_pt);
        } else {
            cairo_line_to(s->cairo_draw, x_pt, y_pt);
        }
    }

    // Trace lunar terminator
    for (int theta_step = theta_step_count; theta_step >= 0; theta_step--) {
        const double theta = theta_step * M_PI / theta_step_count;

        const double x_c = cos(theta);
        const double y_c = sin(theta) * cos(crescent_size);

        const double x_pt = x_canvas + size_cairo * (x_c * cos(crescent_pa) - y_c * sin(crescent_pa));
        const double y_pt = y_canvas - size_cairo * (x_c * sin(crescent_pa) + y_c * cos(crescent_pa));
        cairo_line_to(s->cairo_draw, x_pt, y_pt);
    }

    // Fill illuminate portion of the Moon
    cairo_close_path(s->cairo_draw);
    cairo_fill(s->cairo_draw);

    // If requested, shade the parts of the Moon's disc which lie within the Earth's shadow
    if (s->solar_system_moon_earth_shadow) {
        draw_earth_shadow(s, x_canvas, y_canvas, size_cairo, ra, dec, julian_date, 0, 1);
    }

    // Don't allow text labels to be placed over this object
    {
        double x_exclusion_0, y_exclusion_0;
        double x_exclusion_1, y_exclusion_1;
        fetch_graph_coordinates(x_canvas - size_cairo, y_canvas - size_cairo,
                                &x_exclusion_0, &y_exclusion_0, s);
        fetch_graph_coordinates(x_canvas + size_cairo, y_canvas + size_cairo,
                                &x_exclusion_1, &y_exclusion_1, s);
        chart_add_label_exclusion(page, s,
                                  x_exclusion_0, x_exclusion_1,
                                  y_exclusion_0, y_exclusion_1);
    }

    // How far should we move this label to the side of the planet, to avoid writing text on top of the planet?
    const double horizontal_offset = size_cairo + 0.075 * s->cm;

    // Label this solar system object
    chart_label_buffer(page, s, label_colour, label,
                       (label_position[2]){
                           {x, y, 0, horizontal_offset, 0, -1, 0},
                           {x, y, 0, -horizontal_offset, 0, 1, 0}
                       }, 2,
                       0, 0, 1.4 * s->label_font_size_scaling * s->solar_system_label_size,
                       s->solar_system_label_bold, 0, 0, 0, must_display, 1);
}

//! draw_sun - Draw a representation of the Moon's phase onto the chart.
//! \param [in] s - A <chart_config> structure defining the properties of the star chart to be drawn.
//! \param [in] page - A <cairo_page> structure defining the cairo drawing context.
//! \param [in] label_colour - The colour to use when labelling the object.
//! \param [in] x - Tangent-plane coordinates of this object (radians)
//! \param [in] y - Tangent-plane coordinates of this object (radians)
//! \param [in] ang_size - Angular size of the Sun (diameter; arcseconds)
//! \param [in] label - Text label to place next to this object
//! \param [in] must_display - Boolean indicating whether the label for this object must be displayed

void draw_sun(chart_config *s, cairo_page *page, const colour label_colour,
              const double x, const double y, const double ang_size, const char *label,
              const int must_display) {
    // Convert tangent-plane coordinates into cairo pixel coordinates
    double x_canvas, y_canvas;
    fetch_canvas_coordinates(&x_canvas, &y_canvas, x, y, s);

    // Calculate scaling of Cairo units per degree on the sky
    const double angle_scaling = cairo_units_per_degree(s);

    // Calculate the radius of this object on tha canvas
    const double size_cairo = (ang_size / 2 / 3600.) * s->solar_system_sun_actual_size_scaling * angle_scaling;

    // Draw a circular splodge on the star chart
    cairo_set_source_rgba(s->cairo_draw, s->solar_system_sun_col.red, s->solar_system_sun_col.grn,
                          s->solar_system_sun_col.blu, 1);
    cairo_new_path(s->cairo_draw);
    cairo_arc(s->cairo_draw, x_canvas, y_canvas, size_cairo, 0, 2 * M_PI);
    cairo_fill(s->cairo_draw);

    // Don't allow text labels to be placed over this object
    {
        double x_exclusion_0, y_exclusion_0;
        double x_exclusion_1, y_exclusion_1;
        fetch_graph_coordinates(x_canvas - size_cairo, y_canvas - size_cairo,
                                &x_exclusion_0, &y_exclusion_0, s);
        fetch_graph_coordinates(x_canvas + size_cairo, y_canvas + size_cairo,
                                &x_exclusion_1, &y_exclusion_1, s);
        chart_add_label_exclusion(page, s,
                                  x_exclusion_0, x_exclusion_1,
                                  y_exclusion_0, y_exclusion_1);
    }

    // How far should we move this label to the side of the planet, to avoid writing text on top of the planet?
    const double horizontal_offset = size_cairo + 0.075 * s->cm;

    // Label this solar system object
    chart_label_buffer(page, s, label_colour, label,
                       (label_position[2]){
                           {x, y, 0, horizontal_offset, 0, -1, 0},
                           {x, y, 0, -horizontal_offset, 0, 1, 0}
                       }, 2,
                       0, 0, 1.4 * s->label_font_size_scaling * s->solar_system_label_size,
                       s->solar_system_label_bold, 0, 0, 0, must_display, 1);
}

//! plot_solar_system - Plot the positions of solar system objects.
//! \param [in] s - A <chart_config> structure defining the properties of the star chart to be drawn.
//! \param [in|out] page - A <cairo_page> structure defining the cairo drawing context.

void plot_solar_system(chart_config *s, cairo_page *page) {
    // Loop over all the objects to display
    for (int render_index = 0; render_index < s->solar_system_final_count; render_index++) {
        const int obj_id = s->solar_system_ephemeris_data_sorted[render_index].index;
        const ephemeris *e = &s->solar_system_ephemeris_data[obj_id];

        // Cannot plot objects with empty ephemeris data structures
        if (e->point_count > 0) {
            // Look up the celestial coordinates of this object
            const double jd_tt = e->data[0].jd; // TT
            const double ra = e->data[0].ra; // radians
            const double dec = e->data[0].dec; // radians
            const double ang_size = e->data[0].angular_size; // diameter; arcseconds
            const double mag = e->data[0].mag;
            const double sun_pa = e->data[0].sun_pa; // radians
            const int is_comet = e->is_comet;

            // Check whether this is the Moon
            const int is_moon = ((str_cmp_no_case(e->obj_id, "P301") == 0) ||
                                 (str_cmp_no_case(e->obj_id, "moon") == 0));

            // Check whether this is the Sun
            const int is_sun = (str_cmp_no_case(e->obj_id, "sun") == 0);

            // Work out whether to show objects below the horizon
            int allow_below_horizon = 0;
            if (s->show_sun_in_front_of_ground) allow_below_horizon |= is_sun;
            if (s->show_planets_in_front_of_ground) allow_below_horizon = 1;

            // Work out coordinates of this object on the star chart (tangent plane coordinates)
            double x, y; // radians
            plane_project(&x, &y, s, ra, dec, epoch_j2000, allow_below_horizon);

            // Ignore this object if it falls outside the plot area
            if ((!gsl_finite(x)) || (!gsl_finite(y)) ||
                (x < s->x_min) || (x > s->x_max) || (y < s->y_min) || (y > s->y_max)) {
                continue;
            }

            // Work out which colour to use for this object
            const int colour_index = obj_id % s->solar_system_colour_final_count;
            const colour colour_final = s->solar_system_colour[colour_index];

            const int colour_label_index = obj_id % s->solar_system_label_colour_final_count;
            const colour colour_label_final = s->solar_system_label_colour[colour_label_index];

            // Check whether this object is in the lists of objects to label or highlight, either by name or by ID
            int label_by_name, label_by_id, highlight_by_name, highlight_by_id;
            config_check_custom_labels(s, s->solar_system_labels[obj_id], &label_by_name, &highlight_by_name);
            config_check_custom_labels(s, e->obj_id, &label_by_id, &highlight_by_id);
            const int must_highlight = highlight_by_name || highlight_by_id;
            const int must_label = (label_by_name > 0) || (label_by_id > 0);

            // The labels of objects in <must_label_objects>, and of highlighted objects, must be displayed. So must
            // all solar system labels if <must_show_all_ephemeris_labels> is set.
            const int must_display = s->must_show_all_ephemeris_labels || must_highlight || must_label;

            // Draw this object
            if (is_moon && s->solar_system_show_moon_phase) {
                // Show Moon with representation of phase
                draw_moon(s, page, colour_label_final, x, y, ra, dec, ang_size, jd_tt,
                          s->solar_system_labels[obj_id], must_display);
            } else if (is_sun && s->solar_system_sun_actual_size) {
                // Show Sun at actual scale
                draw_sun(s, page, colour_label_final, x, y, ang_size, s->solar_system_labels[obj_id],
                         must_display);
            } else {
                // If object is fainter than mag limit, then ensure the splodge we draw is not too small
                const double mag_size = gsl_min(mag, s->solar_system_minimum_size);

                // Draw a circular splodge on the star chart, or a sparkle if it is highlighted
                draw_solar_system_object(s, page, colour_final, colour_label_final,
                                         mag_size, x, y, is_comet, sun_pa,
                                         s->solar_system_labels[obj_id],
                                         NULL, must_display,
                                         must_highlight, s->solar_system_label_size,
                                         s->solar_system_label_bold, NULL, NULL);
            }
        }
    }
}
