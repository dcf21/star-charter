// galaxyMap.c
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
#include <stdint.h>
#include <string.h>
#include <math.h>

#include <cairo/cairo.h>

#include <gsl/gsl_math.h>


#include "astroGraphics/galaxyMap.h"
#include "coreUtils/asciiDouble.h"
#include "coreUtils/errorReport.h"
#include "mathsTools/julianDate.h"
#include "mathsTools/precession.h"
#include "mathsTools/projection.h"
#include "mathsTools/sphericalTrig.h"
#include "settings/chart_config.h"
#include "vectorGraphics/cairo_page.h"

//! The dimensions of the binary map of the Milky Way, as read from disk.
static int map_h_size, map_v_size;

//! Array into which we read the binary file defining the map of the Milky Way
static unsigned char *galaxy_data = NULL;

//! read_galaxy_map - Read the map of the Milky Way from binary file on disk into the array <galaxy_data>.
//! \param [in] s - A <chart_config> structure defining the properties of the star chart to be drawn.

void read_galaxy_map(const chart_config *s) {
    FILE *in;
    if (galaxy_data != NULL) return;

    in = fopen(s->galaxy_map_filename, "r");
    if (in == NULL) stch_fatal(__FILE__, __LINE__, "Could not open galaxy map data file");
    dcf_fread((void *) &map_h_size, sizeof(int), 1, in, s->galaxy_map_filename, __FILE__, __LINE__);
    dcf_fread((void *) &map_v_size, sizeof(int), 1, in, s->galaxy_map_filename, __FILE__, __LINE__);
    // The map is kept for the lifetime of the program, and reused by every chart we draw. It is freed by
    // <galaxy_map_shutdown>.
    galaxy_data = (unsigned char *) malloc(map_h_size * map_v_size);
    if (galaxy_data == NULL) stch_fatal(__FILE__, __LINE__, "Malloc fail");
    dcf_fread((void *) galaxy_data, sizeof(char), map_h_size * map_v_size, in, s->galaxy_map_filename,
              __FILE__, __LINE__);
    fclose(in);
}

//! galaxy_map_shutdown - Free the map of the Milky Way, if it has been read from disk

void galaxy_map_shutdown() {
    free(galaxy_data);
    galaxy_data = NULL;
}

//! premultiply - Convert a colour into premultiplied-alpha form, as used by Cairo's ARGB32 pixel format.
//! Blending colours in premultiplied form means that a partially-transparent sky, composited over any flat
//! background, looks the same as if the blending had been done with opaque colours over that background.
//! \param [in] c - The colour to convert, with straight (non-premultiplied) alpha.
//! \return - The colour with its RGB components multiplied by its alpha.

static colour premultiply(const colour c) {
    return (colour){c.red * c.alpha, c.grn * c.alpha, c.blu * c.alpha, c.alpha};
}

//! mix_colours - Return the weighted sum of two premultiplied colours, including their alpha components.
//! \param [in] a - The first colour
//! \param [in] w_a - The weight of the first colour
//! \param [in] b - The second colour
//! \param [in] w_b - The weight of the second colour
//! \return - The weighted sum <a * w_a + b * w_b>

static colour mix_colours(const colour a, const double w_a, const colour b, const double w_b) {
    return (colour){
        a.red * w_a + b.red * w_b,
        a.grn * w_a + b.grn * w_b,
        a.blu * w_a + b.blu * w_b,
        a.alpha * w_a + b.alpha * w_b
    };
}

//! max_colours - Return the component-wise maximum of two premultiplied colours, including their alpha components.
//! \param [in] a - The first colour
//! \param [in] b - The second colour
//! \return - The component-wise maximum of <a> and <b>

static colour max_colours(const colour a, const colour b) {
    return (colour){
        gsl_max(a.red, b.red),
        gsl_max(a.grn, b.grn),
        gsl_max(a.blu, b.blu),
        gsl_max(a.alpha, b.alpha)
    };
}

//! plot_galaxy_map - Render a shaded map of the Milky Way into the background of this star chart. The alpha
//! components of the colours <galaxy_col0>, <galaxy_col>, <twilight_horizon_col> and <twilight_zenith_col> are
//! honoured, so that a transparent sky can be produced, to be placed over a flat background colour.
//! \param [in] s - A <chart_config> structure defining the properties of the star chart to be drawn.

void plot_galaxy_map(const chart_config *s) {
    int j;
    const int width = s->galaxy_map_width_pixels;
    const int height = (int) (s->galaxy_map_width_pixels * s->aspect);

    if (galaxy_data == NULL) read_galaxy_map(s);

    // Generate image RGB data
    const int stride = cairo_format_stride_for_width(CAIRO_FORMAT_ARGB32, width);

    // Allocate buffer for image data
    unsigned char *pixel_data = malloc(stride * height);

    // Fetch position of the Sun
    double ra_sun, dec_sun; // hours / degrees; epoch J2000.0
    sun_pos_approx(s->julian_date_tt, &ra_sun, &dec_sun);

    // All colour blending is done in premultiplied-alpha form
    const colour galaxy_col0 = premultiply(s->galaxy_col0);
    const colour galaxy_col = premultiply(s->galaxy_col);
    const colour twilight_horizon_col = premultiply(s->twilight_horizon_col);
    const colour twilight_zenith_col = premultiply(s->twilight_zenith_col);
    const colour opaque_white = {1, 1, 1, 1};

    // Render galaxy map into pixel array
#pragma omp parallel for shared(pixel_data, ra_sun, dec_sun) private(j)
    for (j = 0; j < height; j++) {
        const double y = (j / ((double) height) - 0.5) * s->aspect * s->wlin;
        for (int i = 0; i < width; i++) {
            const double x = (i / ((double) width) - 0.5) * s->wlin;
            double ra_j2000, dec_j2000; // radians
            // Work out where each pixel in the star chart maps to, in a rectangular grid of (RA, Dec)
            inv_plane_project(&ra_j2000, &dec_j2000, epoch_j2000, s, x, y);

            // Work out base colour to use for this pixel
            colour colour_base = galaxy_col0;

            // Project point onto galaxy map
            const int x_map = (int) (ra_j2000 / (2 * M_PI) * map_h_size);
            const int y_map = (int) ((dec_j2000 + M_PI / 2) / M_PI * map_v_size);
            if ((x_map < 0) || (x_map >= map_h_size) || (y_map < 0) || (y_map >= map_v_size)) {
                // If this pixel falls outside the galaxy map image we loaded, we set it to white.
                // Cairo's ARGB32 pixel format stores pixels as 32-bit ints.
                *(uint32_t *) (pixel_data + j * stride + 4 * i) = 0xffffffff;
                continue;
            }

            // If we're shading twilight, mix this into the base colour
            if (s->shade_twilight) {
                // Calculate scale height of twilight shading above the horizon
                double alt_scale_height = 20.;
                const double angular_height_degrees = (s->angular_width * 180 / M_PI) * s->aspect;
                alt_scale_height = gsl_min(alt_scale_height, angular_height_degrees * 0.5);

                // Convert (RA, Dec) to local (Alt, Az)
                double alt, az;
                double ra_at_epoch, dec_at_epoch; // radians
                ra_dec_from_j2000(ra_j2000, dec_j2000, s->julian_date_tt, &ra_at_epoch, &dec_at_epoch);
                alt_az(ra_at_epoch, dec_at_epoch, s->julian_date_utc, s->horizon_latitude, s->horizon_longitude, &alt, &az);
                const double alt_degrees = alt * 180 / M_PI;
                const double alt_normalised = gsl_min(1, alt_degrees / alt_scale_height);

                if (alt_normalised >= 0) {
                    // Above the horizon
                    const double w1 = pow(alt_normalised, 0.5);
                    const double w2 = 1 - w1;

                    colour_base = mix_colours(twilight_horizon_col, w2, twilight_zenith_col, w1);
                } else {
                    // Below the horizon, shade everything opaque white
                    colour_base = opaque_white;
                }
            }

            // If we're shading the sky near the Sun, mix this into the base colour
            if (s->shade_near_sun) {
                // Calculate angular distance from the Sun
                const double angular_separation = angDist_RADec(ra_sun * M_PI / 12, dec_sun * M_PI / 180, ra_j2000, dec_j2000);
                const double ang_degrees = angular_separation * 180 / M_PI;
                const double ang_normalised = gsl_max(0, gsl_min(1, ang_degrees / 15.));

                const double w1 = pow(ang_normalised, 0.5);
                const double w2 = 1 - w1;

                colour_base = max_colours(colour_base,
                                          mix_colours(twilight_horizon_col, w2, twilight_zenith_col, w1));
            }

            // If we're shading the region of sky that is not observable, mix this into the base colour
            if (s->shade_not_observable) {
                double best_alt_normalised = 0;

                for (int step = 0; step < 96; step++) {
                    // Julian date for this step; UTC
                    const double julian_date_this = s->julian_date_utc + (step / 96. - 0.5);

                    // Fetch position of the zenith
                    double ra_zenith_at_epoch, dec_zenith_at_epoch; // radians
                    double ra_zenith_j2000, dec_zenith_j2000; // radians
                    get_zenith_position(s->horizon_latitude, s->horizon_longitude, julian_date_this,
                                        &ra_zenith_at_epoch, &dec_zenith_at_epoch);
                    ra_dec_to_j2000(ra_zenith_at_epoch, dec_zenith_at_epoch, julian_date_this,
                                    &ra_zenith_j2000, &dec_zenith_j2000);

                    // Calculate angular distance of zenith from the Sun
                    const double angular_separation = angDist_RADec(
                        ra_sun * M_PI / 12, dec_sun * M_PI / 180,
                        ra_zenith_j2000, dec_zenith_j2000);
                    const double solar_altitude = 90 - angular_separation * 180 / M_PI;

                    // Reject time steps which fall in twilight
                    if (solar_altitude > -4) continue;

                    // Convert (RA, Dec) to local (Alt, Az)
                    double alt, az;
                    double ra_at_epoch, dec_at_epoch;
                    ra_dec_from_j2000(ra_j2000, dec_j2000, julian_date_this, &ra_at_epoch, &dec_at_epoch);
                    alt_az(ra_at_epoch, dec_at_epoch, julian_date_this,
                           s->horizon_latitude, s->horizon_longitude, &alt, &az);
                    const double alt_degrees = alt * 180 / M_PI;
                    const double alt_normalised = gsl_max(0, gsl_min(1, alt_degrees / 20.));
                    if (alt_normalised > best_alt_normalised) best_alt_normalised = alt_normalised;
                }

                const double w1 = pow(best_alt_normalised, 0.5);
                const double w2 = 1 - w1;

                colour_base = max_colours(colour_base,
                                          mix_colours(twilight_horizon_col, w2, twilight_zenith_col, w1));
            }

            // Project point onto galaxy map
            colour colour_final = colour_base;
            if (s->plot_galaxy_map) {
                // Read pixel from the galaxy map image we loaded
                const int c = galaxy_data[x_map + y_map * map_h_size];

                const double alt_normalised = gsl_max(0, gsl_min(0.999, c / 255.));

                const double w1 = alt_normalised;
                const double w2 = 1 - w1;

                // Compute final colour
                colour_final = mix_colours(colour_base, w2, galaxy_col, w1);

                // If we're shading twilight, then mixing must be additive; galaxy cannot be darker than twilight
                if (s->shade_twilight) {
                    colour_final = max_colours(colour_base, colour_final);
                }
            }

            // Cairo's ARGB32 pixel format stores premultiplied-alpha pixels as 32-bit ints, with alpha in most
            // significant byte. Alpha is rounded (not truncated) so that opaque colours, whose blended alpha may
            // differ from 1 by rounding error, remain fully opaque. Since the premultiplied RGB components never
            // exceed alpha, truncating them always gives valid premultiplied pixel values.
            const double alpha_final = gsl_max(0, gsl_min(1, colour_final.alpha));
            *(uint32_t *) (pixel_data + j * stride + 4 * i) =
                    (uint32_t) (255 * colour_final.blu) + // blue
                    ((uint32_t) (255 * colour_final.grn) << (unsigned) 8) + // green
                    ((uint32_t) (255 * colour_final.red) << (unsigned) 16) + // red
                    ((uint32_t) (255 * alpha_final + 0.5) << (unsigned) 24); // alpha
        }
    }

    // Create cairo surface containing image
    cairo_surface_t *surface = cairo_image_surface_create_for_data(pixel_data, CAIRO_FORMAT_ARGB32,
                                                                   width, height,
                                                                   stride);

    // We need to do some coordinate transformations in order to display the image at the right scale...
    cairo_save(s->cairo_draw);

    // Move our coordinate system so the top-left of the star chart is at (0,0), and the star chart's dimensions
    // match those of the image we're about to paint behind it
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
    free(pixel_data);
}
