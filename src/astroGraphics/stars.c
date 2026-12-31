// stars.c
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
#include <ctype.h>
#include <math.h>

#include <gsl/gsl_math.h>

#include "astroGraphics/constellations.h"
#include "astroGraphics/starListReader.h"
#include "astroGraphics/stars.h"
#include "astroGraphics/stars_ancient.h"
#include "coreUtils/errorReport.h"
#include "mathsTools/projection.h"
#include "settings/chart_config.h"
#include "vectorGraphics/cairo_page.h"
#include "vectorGraphics/label_arranger.h"

static int star_drawn_at_resolution(const chart_config *s, const star_definition *sd);

//! strcmp_ascii - Compare two strings, on the basis of ASCII characters only, ignoring UTF8 characters
//! \param [in] in1 - First string
//! \param [in] in2 - Second string
//! \return - strcmp-like comparison of in1 and in2

int strcmp_ascii(const char *in1, const char *in2) {
    char buffer1[256], buffer2[256];
    int j1 = 0, j2 = 0;
    for (int i = 0; in1[i] != '\0' && i < 255; i++) if (isalnum(in1[i])) buffer1[j1++] = in1[i];
    for (int i = 0; in2[i] != '\0' && i < 255; i++) if (isalnum(in2[i])) buffer2[j2++] = in2[i];
    buffer1[j1] = buffer2[j2] = '\0';
    return strcmp(buffer1, buffer2);
}

//! Absolute limits on magnitudes of stars in the input dataset
const double CATALOGUE_MAG_MAX = -2.0;
const double CATALOGUE_MAG_MIN = 14.0;

//! tweak_mag_limits - Tweak the values of <mag_max> and <mag_min>, defining the magnitude limits of the stars we
//! plot, to ensure that (a) there are no <mag_step> intervals at the bright end with no stars in them, and (b) that
//! at the faint end we have no more than <s->maximum_star_count> stars.
//! \param [in|out] s - A <chart_config> structure defining the properties of the star chart to be drawn.
void tweak_magnitude_limits(chart_config *s) {
    // First check that magnitude limits are within valid range
    if (s->mag_min < CATALOGUE_MAG_MAX) s->mag_min = CATALOGUE_MAG_MAX;
    if (s->mag_max < CATALOGUE_MAG_MAX) s->mag_max = CATALOGUE_MAG_MAX;
    if (s->mag_min > CATALOGUE_MAG_MIN) s->mag_min = CATALOGUE_MAG_MIN;
    if (s->mag_max > CATALOGUE_MAG_MIN) s->mag_max = CATALOGUE_MAG_MIN;

    // Start reading the binary star catalogue
    FILE *file = open_binary_star_catalogue();

    // Read the header information from the binary catalogue
    tiling_information tiles = read_binary_star_catalogue_headers(file);

    // Work out how many histogram bins lie between <CATALOGUE_MAG_MAX> and <CATALOGUE_MAG_MIN>
    const int histogram_bins = (int) floor((CATALOGUE_MAG_MIN - CATALOGUE_MAG_MAX) / s->mag_step);

    // A histogram of the number of stars in each <mag_step> interval, which initially has zero in every bin
    int *star_histogram = (int *) calloc(histogram_bins + 1, sizeof(int));
    if (star_histogram == NULL) {
        stch_fatal(__FILE__, __LINE__, "Malloc fail.");
        exit(1);
    }

    // Keep track of how many stars we have put into the histogram
    int included_stars = 0;

    // Find the area of sky covered by this chart, so that we only read the parts of the catalogue that we need
    const field_of_view_circle fov = find_field_of_view_circle(s);

    // Loop over each tiling level
    for (int level = 0;
         (
             (level < tiles.total_level_count) && // Do not exceed deepest tiling level
             ((level == 0) ||
              (object_tilings[level - 1].faintest_mag < s->mag_min) ||
              (included_stars < s->minimum_star_count + 10)
             ) && // Tiling level too faint?
             (included_stars < s->maximum_star_count + 10) // Already got too many stars?
         );
         level++
    ) {
        // Loop over Dec tiles
        for (int dec_index = 0; dec_index < object_tilings[level].dec_bins; dec_index++)
            // Loop over RA tiles
            for (int ra_index = 0; ra_index < object_tilings[level].ra_bins; ra_index++) {
                // Does this tile's sky area fall within field of view?
                if (!test_if_tile_in_field_of_view(&fov, level, ra_index, dec_index)) continue;

                // Work out position of this tile in the binary file
                const int tile_index_in_level = dec_index * object_tilings[level].ra_bins + ra_index;
                const int tile_index_in_array = tiles.tile_level_start_index[level] + tile_index_in_level;
                const star_tile_info *tile = &tiles.tile_info[tile_index_in_array];
                const unsigned long int tile_file_pos = (tiles.file_stars_start_position +
                                                         tile->file_position * sizeof(star_definition));

                // Seek to correct position in the binary file
                fseek(file, (long) tile_file_pos, SEEK_SET);

                // Loop over each star in turn
                for (int star_index = 0; star_index < tile->star_count; star_index++) {
                    // Read the star from disk
                    star_definition sd;
                    if (read_star_from_binary_catalogue(file, s, &sd) != 0) break;

                    // Draw a multiple-star system, or its components if the chart resolves them
                    if (!star_drawn_at_resolution(s, &sd)) continue;

                    // Work out which histogram bin this star falls into
                    int mag_bin_index = (int) floor((sd.mag - CATALOGUE_MAG_MAX) / s->mag_step);

                    // If the star is brighter than <mag_max>, pretend it has magnitude <mag_max> to avoid over-running
                    // array
                    if (mag_bin_index < 0) mag_bin_index = 0;

                    // Work out where star appears on chart
                    double x, y;
                    plane_project(&x, &y, s, sd.ra, sd.dec, epoch_j2000, 0);

                    // Ignore this star if it falls outside the plot area
                    if ((!gsl_finite(x)) || (!gsl_finite(y)) || (x < s->x_min) || (x > s->x_max) || (y < s->y_min) ||
                        (y > s->y_max))
                        continue;

                    // Add this star to the histogram, unless it is fainter than <CATALOGUE_MAG_MIN>
                    if (mag_bin_index <= histogram_bins) star_histogram[mag_bin_index]++;
                    included_stars++;
                }
            }
    }

    // Close the binary file listing all the stars in the sky
    fclose(file);

    // Free up tiling hierarchy information
    free_binary_star_catalogue_headers(&tiles);

    // Loop over the histogram bins, counting the total number of stars
    double new_mag_max = CATALOGUE_MAG_MAX;
    int star_total_count = 0;

    for (int bin_index = 0; bin_index <= histogram_bins; bin_index++) {
        // The maximum brightness of stars in this histogram bin
        double bin_mag_brightest = CATALOGUE_MAG_MAX + bin_index * s->mag_step;

        // star_total_count counts how many stars we've seen so far
        star_total_count += star_histogram[bin_index];

        // If we've not seen fewer than four stars, then reduce the upper brightness used to scale the size of stars
        if (star_total_count < 4) {
            new_mag_max = bin_mag_brightest + s->mag_step;
        }

        // Print debugging message
        if (DEBUG) {
            snprintf(temp_err_string, FNAME_LENGTH, "Number of stars brighter than mag %6.2f = %6d", bin_mag_brightest,
                     star_total_count);
            stch_log(temp_err_string);
        }

        // If we've not yet had a minimum allowable number of stars, then include fainter stars
        if ((star_total_count < s->minimum_star_count) && (bin_mag_brightest > s->mag_min)) {
            s->mag_min = bin_mag_brightest;
        }

        // If we've exceeded the maximum allowable number of stars, then truncate at magnitude <bin_mag_brightest>
        if ((star_total_count > s->maximum_star_count) && (bin_mag_brightest < s->mag_min)) {
            s->mag_min = bin_mag_brightest;
            if (DEBUG) {
                snprintf(temp_err_string, FNAME_LENGTH, "Truncating stars to mag %6.2f", s->mag_min);
                stch_log(temp_err_string);
            }
            break;
        }
    }

    free(star_histogram);

    // Update the upper brightness limit
    s->mag_highest = gsl_max(s->mag_max, new_mag_max);

    // Only update magnitude upper limit if it is not manually set
    if (!s->mag_max_is_set) {
        s->mag_max = s->mag_highest;
    }
}

//! get_star_size - Calculate the radius of this star, in inches
//! \param [in] s - A <chart_config> structure defining the properties of the star chart to be drawn.
//! \param [in] mag - The magnitude of the star whose radius we are to calculate.
//! \return The radius of the circle we should draw on the page; inches

double get_star_size(const chart_config *s, const double mag) {
    // Normalise the star's brightness into a number of <mag_step> intervals fainter than <mag_max>
    double mag2 = (s->mag_max - mag) / s->mag_step;

    // Truncate size of stars at magMax. But this can make very bright stars look much too faint, so only do this if
    // we're not showing a magnitude scale.
    if ((!s->magnitude_key) && (mag2 > 0)) mag2 = 0;

    // Physical radius of this star on the page, logarithmically scaled as a function of brightness
    mag2 = s->mag_size_norm * 18.64 * pow(s->mag_alpha, mag2);

    const double pt = 1. / 72; // 1 pt
    const double size = 0.75 * 3 * pt * mag2 * 0.0014552083 * 60;
    return size;
}

//! star_drawn_at_resolution - Decide whether to draw a star. Multiple stars are listed both as a record for the whole
//! system and as records for its components, which are never drawn together: the system is drawn while its components
//! would merge into one dot, and the components once they would appear separately. They appear separately when their
//! separation on the page is at least the radius of the dot for the whole system, and at least
//! <multiple_star_resolution> mm. Every record in a hierarchy carries the magnitude of the outermost system in
//! <resolve_mag>, so that the same test is applied to all of them.
//! \param [in] s - A <chart_config> structure defining the properties of the star chart to be drawn.
//! \param [in] sd - The star
//! \return - Boolean flag indicating whether to draw the star

static int star_drawn_at_resolution(const chart_config *s, const star_definition *sd) {
    // Stars which are not part of a multiple-star system are always drawn
    if ((sd->resolve_min <= 0) && (sd->resolve_max <= 0)) return 1;

    // The separation on the page (mm) at which the components of this system appear separately
    const double dot_radius = get_star_size(s, sd->resolve_mag) * 25.4; // mm
    const double separation_mm = gsl_max(s->multiple_star_resolution, dot_radius);

    // Convert into an angle on the sky. <width> is in cm; <angular_width> is in radians.
    const double resolution = (separation_mm / 10.) / s->width * s->angular_width;

    if (resolution < sd->resolve_min) return 0;
    if ((sd->resolve_max > 0) && (resolution >= sd->resolve_max)) return 0;
    return 1;
}

//! draw_object_highlight - Add the path of an eight-pointed sparkle, used to highlight an object, to the current Cairo
//! path. The sparkle has four long spikes (resembling diffraction spikes) aligned with the canvas axes, and four
//! spikes of half the length at 45 degrees to them. The sides of the spikes curve inwards, so that each spike tapers
//! to a fine point and the spikes merge into a small bright core. The caller should fill the path.
//! @param [in] cr - Cairo drawing context.
//! @param [in] x0 - X coordinate of the centre (Cairo pixels).
//! @param [in] y0 - Y coordinate of the centre (Cairo pixels).
//! @param [in] radius - Radius of the star's disc, which sets the size of the sparkle (Cairo pixels).
//! @return - The length of the long spikes, measured from the centre (Cairo pixels)

double draw_object_highlight(cairo_t *const cr, const double x0, const double y0, const double radius) {
    // Length of the long and short spikes, measured from the centre
    const double long_spike = 4 * radius;
    const double short_spike = long_spike / 2;

    // Distance from the centre of the control points of the curves between spikes, which sets the size of the core
    const double core_radius = 0.25 * radius;

    // Trace the outline of the spikes, curving inwards towards the core between each pair of spike tips
    cairo_move_to(cr, x0 + long_spike, y0);
    for (int i = 0; i < 8; i++) {
        const double next_tip_angle = (i + 1) * M_PI / 4;
        const double next_tip_length = ((i + 1) % 2 == 0) ? long_spike : short_spike;
        const double control_angle = i * M_PI / 4 + M_PI / 8;
        const double x_control = x0 + core_radius * cos(control_angle);
        const double y_control = y0 + core_radius * sin(control_angle);

        cairo_curve_to(cr, x_control, y_control, x_control, y_control,
                       x0 + next_tip_length * cos(next_tip_angle), y0 + next_tip_length * sin(next_tip_angle));
    }
    cairo_close_path(cr);

    return long_spike;
}

//! star_labelling_priority - Work out the priority level for labelling this star
//! @param [in] s - A <chart_config> structure defining the properties of the star chart to be drawn.
//! @param [in] name - The English name of the star
//! @param [in] mag - The reference magnitude of the star
//! @param [in] label_counter - Counter of how many stars we have already displayed
//! @param [out] must_label - Boolean indicating whether this label must be displayed
//! @param [out] must_highlight - Boolean indicating whether this object must be highlighted
//! @return - Priority level, or NaN if this label should not be shown

static double star_labelling_priority(const chart_config *s, const char *name, const double mag,
                                      const int label_counter, int *must_label, int *must_highlight) {
    *must_label = 0;
    *must_highlight = 0;

    // Prioritise labels by magnitude
    const double priority = mag;

    // Check if this object is in the lists of objects which must be highlighted, or must or must not be labelled
    int custom_label, highlight;
    config_check_custom_labels(s, name, &custom_label, &highlight);

    // User added object to must_not_label list
    if (custom_label < 0) {
        *must_label = 0;
        *must_highlight = highlight;
        return GSL_NAN;
    }

    // User added object to highlight_objects list
    if (highlight) {
        *must_label = 1;
        *must_highlight = 1;
        return priority;
    }

    // User added object to must_label_objects list
    if (custom_label > 0) {
        *must_label = 1;
        return priority;
    }

    // Show labels for objects brighter than the magnitude limit
    if ((mag < s->star_label_mag_min) && (label_counter < s->maximum_star_label_count)) {
        if (mag <= s->must_label_brighter_than) *must_label = 1;
        return priority;
    }
    return GSL_NAN;
}

//! plot_stars_calculate_magnitude_range - Calculate the range of star magnitudes which will end up on this chart
//! \param [in] s - A <chart_config> structure defining the properties of the star chart to be drawn.
//! \param [in] stars_data_file - A file handle to the binary catalogue of star data.
//! \param [in] tiles - A data structure defining the tiling scheme used for storing star data.
//! \param [out] star_counter - The total number of stars which will end up on this star chart.
//! \param [out] star_mag_faintest - The V-band magnitude of the faintest which will end up on this star chart.
//! \param [out] star_mag_brightest - The V-band magnitude of the brightest which will end up on this star chart.

void plot_stars_calculate_magnitude_range(chart_config *s, FILE *stars_data_file, const tiling_information *tiles,
                                          int *star_counter, double *star_mag_faintest, double *star_mag_brightest) {
    // Reset the star counter
    *star_counter = 0;

    // Initial values of the magnitude range
    *star_mag_brightest = 30;
    *star_mag_faintest = -4;

    // Find the area of sky covered by this chart, so that we only read the parts of the catalogue that we need
    const field_of_view_circle fov = find_field_of_view_circle(s);

    // Loop over each tiling level
    for (int level = 0;
         (
             (level < (*tiles).total_level_count) && // Do not exceed deepest tiling level
             ((level == 0) || (object_tilings[level - 1].faintest_mag < s->mag_min)) // Tiling level too faint?
         );
         level++
    ) {
        // Loop over Dec tiles
        for (int dec_index = 0; dec_index < object_tilings[level].dec_bins; dec_index++)
            // Loop over RA tiles
            for (int ra_index = 0; ra_index < object_tilings[level].ra_bins; ra_index++) {
                // Does this tile's sky area fall within field of view?
                if (!test_if_tile_in_field_of_view(&fov, level, ra_index, dec_index)) continue;

                // Work out position of this tile in the binary stars_data_file
                const int tile_index_in_level = dec_index * object_tilings[level].ra_bins + ra_index;
                const int tile_index_in_array = (*tiles).tile_level_start_index[level] + tile_index_in_level;
                const star_tile_info *tile = &(*tiles).tile_info[tile_index_in_array];
                const unsigned long int tile_file_pos = ((*tiles).file_stars_start_position +
                                                         tile->file_position * sizeof(star_definition));

                // Seek to correct position in the binary stars_data_file
                fseek(stars_data_file, (long) tile_file_pos, SEEK_SET);

                // Loop over each star in turn
                for (int star_index = 0; star_index < tile->star_count; star_index++) {
                    // Read the star from disk
                    star_definition sd;
                    if (read_star_from_binary_catalogue(stars_data_file, s, &sd) != 0) break;

                    // Draw a multiple-star system, or its components if the chart resolves them
                    if (!star_drawn_at_resolution(s, &sd)) continue;

                    // Stars are sorted in order of brightness, so can stop processing this tile if we find one that is
                    // too faint
                    if (sd.mag > s->mag_min) break;

                    // Work out coordinates of this star on the star chart
                    double x, y;
                    plane_project(&x, &y, s, sd.ra, sd.dec, epoch_j2000, 0);

                    // Ignore this star if it falls outside the plot area
                    if ((!gsl_finite(x)) || (!gsl_finite(y)) ||
                        (x < s->x_min) || (x > s->x_max) || (y < s->y_min) || (y > s->y_max)) {
                        continue;
                    }

                    // Count the total number of stars of the star chart
                    (*star_counter)++;

                    // Keep track of the range of star brightnesses
                    if (sd.mag < (*star_mag_brightest)) *star_mag_brightest = sd.mag;
                    if (sd.mag > (*star_mag_faintest)) *star_mag_faintest = sd.mag;
                    if (sd.mag < s->mag_highest) s->mag_highest = sd.mag;
                }
            }
    }
}

//! plot_stars_path - Draw stars to the current Cairo path
//! \param [in] s - A <chart_config> structure defining the properties of the star chart to be drawn.
//! \param [in] stars_data_file - A file handle to the binary catalogue of star data.
//! \param [in] tiles - A data structure defining the tiling scheme used for storing star data.
//! \param [in] radius_multiplier - Factor by which to multiply the radius of each star
//! \param [in] clockwise - If true, stroke the stars clockwise, otherwise anticlockwise.
//! \return void

void plot_stars_path(const chart_config *s, FILE *stars_data_file, const tiling_information *tiles,
                     const double radius_multiplier, const int clockwise) {
    double start_angle, end_angle;

    if (clockwise) {
        start_angle = 0;
        end_angle = 2 * M_PI;
    } else {
        start_angle = 2 * M_PI;
        end_angle = 0;
    }

    // Find the area of sky covered by this chart, so that we only read the parts of the catalogue that we need
    const field_of_view_circle fov = find_field_of_view_circle(s);

    // Draw stars -- Loop over each tiling level
    for (int level = 0;
         (
             (level < (*tiles).total_level_count) && // Do not exceed deepest tiling level
             ((level == 0) || (object_tilings[level - 1].faintest_mag < s->mag_min)) // Tiling level too faint?
         );
         level++
    ) {
        // Loop over Dec tiles
        for (int dec_index = 0; dec_index < object_tilings[level].dec_bins; dec_index++)
            // Loop over RA tiles
            for (int ra_index = 0; ra_index < object_tilings[level].ra_bins; ra_index++) {
                // Does this tile's sky area fall within field of view?
                if (!test_if_tile_in_field_of_view(&fov, level, ra_index, dec_index)) continue;

                // Work out position of this tile in the binary stars_data_file
                const int tile_index_in_level = dec_index * object_tilings[level].ra_bins + ra_index;
                const int tile_index_in_array = (*tiles).tile_level_start_index[level] + tile_index_in_level;
                const star_tile_info *tile = &(*tiles).tile_info[tile_index_in_array];
                const unsigned long int tile_file_pos = ((*tiles).file_stars_start_position +
                                                         tile->file_position * sizeof(star_definition));

                // Seek to correct position in the binary stars_data_file
                fseek(stars_data_file, (long) tile_file_pos, SEEK_SET);

                // Loop over each star in turn
                for (int star_index = 0; star_index < tile->star_count; star_index++) {
                    // Read the star from disk
                    star_definition sd;
                    if (read_star_from_binary_catalogue(stars_data_file, s, &sd) != 0) break;

                    // Draw a multiple-star system, or its components if the chart resolves them
                    if (!star_drawn_at_resolution(s, &sd)) continue;

                    // Stars are sorted in order of brightness, so can stop processing this tile if we find one that is
                    // too faint
                    if (sd.mag > s->mag_min) break;

                    // Work out coordinates of this star on the star chart
                    double x, y;
                    plane_project(&x, &y, s, sd.ra, sd.dec, epoch_j2000, 0);

                    // Ignore this star if it falls outside the plot area
                    if ((!gsl_finite(x)) || (!gsl_finite(y)) ||
                        (x < s->x_min) || (x > s->x_max) || (y < s->y_min) || (y > s->y_max)) {
                        continue;
                    }

                    // Calculate the radius of this star on tha canvas
                    const double size = get_star_size(s, sd.mag) * radius_multiplier; // inches

                    // Draw a circular splodge on the star chart
                    const double size_canvas = size * s->dpi; // Cairo pixels
                    double x_canvas, y_canvas;
                    fetch_canvas_coordinates(&x_canvas, &y_canvas, x, y, s);
                    cairo_arc(s->cairo_draw, x_canvas, y_canvas, size_canvas, start_angle, end_angle);
                    cairo_close_path(s->cairo_draw);
                }
            }
    }
}

//! plot_stars_draw - Draw stars onto the Cairo canvas
//! \param [in] s - A <chart_config> structure defining the properties of the star chart to be drawn.
//! \param [in|out] page - A <cairo_page> structure defining the cairo drawing context.
//! \param [in] stars_data_file - A file handle to the binary catalogue of star data.
//! \param [in] tiles - A data structure defining the tiling scheme used for storing star data.
//! \return The total number of text labels we rendered onto the chart

int plot_stars_draw(chart_config *s, cairo_page *page, FILE *stars_data_file, const tiling_information *tiles) {
    // Count the number of star labels we produce
    int label_counter = 0;

    // If requested, clip around stars
    const cairo_fill_rule_t old_fill_rule = cairo_get_fill_rule(s->cairo_draw);
    const double star_clip_margin = 0.91;
    if (s->star_clip_outline) {
        cairo_save(s->cairo_draw);
        cairo_set_fill_rule(s->cairo_draw, CAIRO_FILL_RULE_EVEN_ODD);
        cairo_new_path(s->cairo_draw);
        chart_edge_line_path(s, 0);
        plot_stars_path(s, stars_data_file, tiles, 1 / star_clip_margin, 1);
        plot_stars_path(s, stars_data_file, tiles, star_clip_margin, 1);
        cairo_clip(s->cairo_draw);
    }

    // Find the area of sky covered by this chart, so that we only read the parts of the catalogue that we need
    const field_of_view_circle fov = find_field_of_view_circle(s);

    // Draw stars -- Loop over each tiling level
    for (int level = 0;
         (
             (level < (*tiles).total_level_count) && // Do not exceed deepest tiling level
             ((level == 0) || (object_tilings[level - 1].faintest_mag < s->mag_min)) // Tiling level too faint?
         );
         level++
    ) {
        // Loop over Dec tiles
        for (int dec_index = 0; dec_index < object_tilings[level].dec_bins; dec_index++)
            // Loop over RA tiles
            for (int ra_index = 0; ra_index < object_tilings[level].ra_bins; ra_index++) {
                // Does this tile's sky area fall within field of view?
                if (!test_if_tile_in_field_of_view(&fov, level, ra_index, dec_index)) continue;

                // Work out position of this tile in the binary stars_data_file
                const int tile_index_in_level = dec_index * object_tilings[level].ra_bins + ra_index;
                const int tile_index_in_array = (*tiles).tile_level_start_index[level] + tile_index_in_level;
                const star_tile_info *tile = &(*tiles).tile_info[tile_index_in_array];
                const unsigned long int tile_file_pos = ((*tiles).file_stars_start_position +
                                                         tile->file_position * sizeof(star_definition));

                // Seek to correct position in the binary stars_data_file
                fseek(stars_data_file, (long) tile_file_pos, SEEK_SET);

                // Loop over each star in turn
                for (int star_index = 0; star_index < tile->star_count; star_index++) {
                    // Read the star from disk
                    star_definition sd;
                    if (read_star_from_binary_catalogue(stars_data_file, s, &sd) != 0) break;

                    // Draw a multiple-star system, or its components if the chart resolves them
                    if (!star_drawn_at_resolution(s, &sd)) continue;

                    // Stars are sorted in order of brightness, so can stop processing this tile if we find one that is
                    // too faint
                    if (sd.mag > s->mag_min) break;

                    // Work out coordinates of this star on the star chart
                    double x, y;
                    plane_project(&x, &y, s, sd.ra, sd.dec, epoch_j2000, 0);

                    // Ignore this star if it falls outside the plot area
                    if ((!gsl_finite(x)) || (!gsl_finite(y)) ||
                        (x < s->x_min) || (x > s->x_max) || (y < s->y_min) || (y > s->y_max)) {
                        continue;
                    }

                    // Calculate the radius of this star on the canvas
                    const double size_multiplier = (s->star_style == SW_STAR_STYLE_ANCIENT) ? 2.5 : 1;
                    const double size = get_star_size(s, sd.mag) * size_multiplier; // inches

                    // Consider whether to write a text label nest to this star, and whether to highlight it
                    int label_must_display, object_must_highlight;
                    double label_priority = star_labelling_priority(
                        s, sd.name3, sd.mag, label_counter, &label_must_display, &object_must_highlight);

                    // Optionally, only label stars within the highlighted constellation
                    if (isfinite(label_priority) &&
                        !constellation_object_may_be_labelled(s, sd.ra * 12 / M_PI, sd.dec * 180 / M_PI)) {
                        label_priority = GSL_NAN;
                    }

                    // Draw a circular splodge on the star chart, or an eight-pointed star if it is highlighted
                    const double size_canvas = size * s->dpi; // Cairo pixels
                    double exclusion_radius = size_canvas; // Cairo pixels
                    double x_canvas, y_canvas;
                    fetch_canvas_coordinates(&x_canvas, &y_canvas, x, y, s);
                    cairo_set_source_rgba(s->cairo_draw, s->star_col.red, s->star_col.grn, s->star_col.blu,
                                          s->star_col.alpha);
                    cairo_new_path(s->cairo_draw);
                    if (object_must_highlight) {
                        exclusion_radius = draw_object_highlight(s->cairo_draw, x_canvas, y_canvas, size_canvas);
                    } else if (s->star_style == SW_STAR_STYLE_NORMAL) {
                        cairo_arc(s->cairo_draw, x_canvas, y_canvas, size_canvas, 0, 2 * M_PI);
                    } else {
                        draw_ancient_star(s->cairo_draw, x_canvas, y_canvas, sd.mag, size_canvas);
                    }
                    cairo_fill(s->cairo_draw);

                    // Don't allow text labels to be placed over this star
                    {
                        double x_exclusion_0, y_exclusion_0;
                        double x_exclusion_1, y_exclusion_1;
                        fetch_graph_coordinates(x_canvas - exclusion_radius, y_canvas - exclusion_radius,
                                                &x_exclusion_0, &y_exclusion_0, s);
                        fetch_graph_coordinates(x_canvas + exclusion_radius, y_canvas + exclusion_radius,
                                                &x_exclusion_1, &y_exclusion_1, s);
                        // A label written over a faint star is still readable, so if a label has nowhere clear to
                        // go, overlapping faint stars costs less than overlapping bright ones or other labels
                        const double exclusion_weight = (sd.mag > 4) ? 0.2 : 1;
                        chart_add_label_exclusion_weighted(page, s,
                                                           x_exclusion_0, x_exclusion_1,
                                                           y_exclusion_0, y_exclusion_1, exclusion_weight);
                    }

                    // Add labels to the collision map, so labels placed later avoid them. This includes labels which
                    // must be displayed, which are placed first and would otherwise be overwritten by later labels.
                    const int label_add_to_collision_map = 1;

                    // The font size of the text labels next to this star
                    const double star_label_font_size = 1.2 * s->label_font_size_scaling * s->star_label_size;

                    if (isfinite(label_priority)) {
                        // Do we show an English name for this star?
                        const int show_name3 = s->star_names && (sd.name3[0] != '\0') && (sd.name3[0] != '-') &&
                                               (strcmp_ascii(sd.name3, sd.name2) != 0);

                        // Do we show a variable-star designation for this star?
                        const int show_name4 = s->star_variable_labels && (sd.name4[0] != '\0') && (sd.name4[0] != '-');

                        // Do we show a Bayer designation for this star?
                        const int show_name1 = s->star_bayer_labels && (sd.name1[0] != '\0') && (sd.name1[0] != '-');

                        // Do we show a Flamsteed number for this star?
                        const int show_name5 =
                                s->star_flamsteed_labels && (sd.name5[0] != '\0') && (sd.name5[0] != '-');

                        // Do we show a catalogue number for this star
                        const int show_cat = s->star_catalogue_numbers &&
                                             ((s->star_catalogue == SW_CAT_HIP) || (s->star_catalogue == SW_CAT_YBSC) ||
                                              (s->star_catalogue == SW_CAT_HD));

                        // Does this star have multiple text labels associated with it?
                        const int show_star_magnitude = ((s->star_mag_labels == SW_MAG_LABEL_ON) ||
                                                         ((s->star_mag_labels == SW_MAG_LABEL_AAVSO) &&
                                                          (sd.mag_bv >= -0.2) && (sd.mag_bv <= 0.7)));
                        const int star_label_count = (show_name3 + show_name1 + show_name4 + show_name5 +
                                                      show_cat + show_star_magnitude);
                        const int multiple_labels = (star_label_count > 1) && s->star_allow_multiple_labels;

                        // How far should we move this label to the side of the star, to avoid writing text on top of
                        // the star?
                        const double horizontal_offset = exclusion_radius + 0.075 * s->cm;

                        // Possible positions for the text labels next to this star
                        label_position label_positions[MAX_POINT_LABEL_POSITIONS];
                        const int label_position_count = chart_label_point_positions(label_positions, page, s, x, y,
                                                                                     horizontal_offset);

                        // Write an English name next to this star
                        if (show_name3) {
                            strcpy(temp_err_string, sd.name3);

                            // Replace underscores with spaces
                            for (int k = 0; temp_err_string[k] > '\0'; k++)
                                if (temp_err_string[k] == '_') temp_err_string[k] = ' ';

                            chart_label_buffer(page, s, s->star_label_col, temp_err_string,
                                               label_positions, label_position_count,
                                               multiple_labels, 0, star_label_font_size,
                                               s->star_label_bold, 0, 0, label_priority,
                                               label_must_display, label_add_to_collision_map);
                            chart_label_buffer_allow_minor_collisions(page, POINT_LABEL_MINOR_COLLISION_LIMIT);
                            label_counter++;
                            if (!s->star_allow_multiple_labels) continue;
                        }

                        // Write a Bayer designation next to this star
                        if (show_name1) {
                            chart_label_buffer(page, s, s->star_label_col, sd.name1,
                                               label_positions, label_position_count,
                                               multiple_labels, 0, star_label_font_size,
                                               s->star_label_bold, 0, 0, label_priority,
                                               label_must_display, label_add_to_collision_map);
                            chart_label_buffer_allow_minor_collisions(page, POINT_LABEL_MINOR_COLLISION_LIMIT);
                            label_counter++;
                            if (!s->star_allow_multiple_labels) continue;
                        }

                        // Write a Flamsteed number next to this star
                        if (show_name5) {
                            chart_label_buffer(page, s, s->star_label_col, sd.name5,
                                               label_positions, label_position_count,
                                               multiple_labels, 0, star_label_font_size,
                                               s->star_label_bold, 0, 0, label_priority,
                                               label_must_display, label_add_to_collision_map);
                            chart_label_buffer_allow_minor_collisions(page, POINT_LABEL_MINOR_COLLISION_LIMIT);
                            label_counter++;
                            if (!s->star_allow_multiple_labels) continue;
                        }

                        // Write variable star designation next to this star
                        if (show_name4) {
                            strcpy(temp_err_string, sd.name4);

                            // Replace underscores with spaces
                            for (int k = 0; temp_err_string[k] > '\0'; k++)
                                if (temp_err_string[k] == '_') temp_err_string[k] = ' ';

                            chart_label_buffer(page, s, s->star_label_col, temp_err_string,
                                               label_positions, label_position_count,
                                               multiple_labels, 0, star_label_font_size,
                                               s->star_label_bold, 0, 0, label_priority,
                                               label_must_display, label_add_to_collision_map);
                            chart_label_buffer_allow_minor_collisions(page, POINT_LABEL_MINOR_COLLISION_LIMIT);
                            label_counter++;
                            if (!s->star_allow_multiple_labels) continue;
                        }

                        // Write a catalogue number next to this star
                        if (show_cat) {
                            if ((s->star_catalogue == SW_CAT_HIP) && (sd.hip_num > 0)) {
                                // Write a Hipparcos number
                                snprintf(temp_err_string, FNAME_LENGTH, "HIP%d", sd.hip_num);
                                chart_label_buffer(page, s, s->star_label_col, temp_err_string,
                                                   label_positions, label_position_count,
                                                   multiple_labels, 0, star_label_font_size,
                                                   s->star_label_bold, 0, 0, label_priority,
                                                   label_must_display, label_add_to_collision_map);
                                chart_label_buffer_allow_minor_collisions(page, POINT_LABEL_MINOR_COLLISION_LIMIT);
                            } else if ((s->star_catalogue == SW_CAT_YBSC) && (sd.ybsn_num > 0)) {
                                // Write an HR number (i.e. Yale Bright Star Catalog number)
                                snprintf(temp_err_string, FNAME_LENGTH, "HR%d", sd.ybsn_num);
                                chart_label_buffer(page, s, s->star_label_col, temp_err_string,
                                                   label_positions, label_position_count,
                                                   multiple_labels, 0, star_label_font_size,
                                                   s->star_label_bold, 0, 0, label_priority,
                                                   label_must_display, label_add_to_collision_map);
                                chart_label_buffer_allow_minor_collisions(page, POINT_LABEL_MINOR_COLLISION_LIMIT);
                            } else if ((s->star_catalogue == SW_CAT_HD) && (sd.hd_num > 0)) {
                                // Write a Henry Draper number
                                snprintf(temp_err_string, FNAME_LENGTH, "HD%d", sd.hd_num);
                                chart_label_buffer(page, s, s->star_label_col, temp_err_string,
                                                   label_positions, label_position_count,
                                                   multiple_labels, 0, star_label_font_size,
                                                   s->star_label_bold, 0, 0, label_priority,
                                                   label_must_display, label_add_to_collision_map);
                                chart_label_buffer_allow_minor_collisions(page, POINT_LABEL_MINOR_COLLISION_LIMIT);
                            }
                            label_counter++;
                            if (!s->star_allow_multiple_labels) continue;
                        }

                        // Write the magnitude of this star next to it
                        if (show_star_magnitude) {
                            char label_buffer[FNAME_LENGTH];
                            if (s->star_mag_labels == SW_MAG_LABEL_ON) {
                                snprintf(label_buffer, FNAME_LENGTH, "%.1f", sd.mag);
                            } else {
                                snprintf(label_buffer, FNAME_LENGTH, "%.0f", sd.mag * 10.);
                            }
                            chart_label_buffer(page, s, s->star_label_col, label_buffer,
                                               label_positions, label_position_count,
                                               multiple_labels, 0, star_label_font_size,
                                               s->star_label_bold, 0, 0, label_priority - 0.000001,
                                               label_must_display, label_add_to_collision_map);
                            chart_label_buffer_allow_minor_collisions(page, POINT_LABEL_MINOR_COLLISION_LIMIT);
                            label_counter++;
                            if (!s->star_allow_multiple_labels) continue;
                        }
                    }
                }
            }
    }

    // If we set a clipping mask, unset it now
    if (s->star_clip_outline) {
        cairo_restore(s->cairo_draw);
        cairo_set_fill_rule(s->cairo_draw, old_fill_rule);
    }

    // Return the number of labels we created
    return label_counter;
}

//! plot_stars - Plot stars onto the star chart
//! \param [in|out] s - A <chart_config> structure defining the properties of the star chart to be drawn.
//! \param [in|out] page - A <cairo_page> structure defining the cairo drawing context.

void plot_stars(chart_config *s, cairo_page *page) {
    // Start reading the binary star catalogue
    FILE *stars_data_file = open_binary_star_catalogue();

    // Read the header information from the binary catalogue
    tiling_information tiles = read_binary_star_catalogue_headers(stars_data_file);

    // Count the number of stars we have labelled, and make sure it doesn't exceed <s->maximum_star_label_count>
    int star_counter = 0;
    double star_mag_faintest;
    double star_mag_brightest;

    // Calculate the range of magnitudes of stars we are going to render onto this chart
    plot_stars_calculate_magnitude_range(s, stars_data_file, &tiles, &star_counter,
                                         &star_mag_faintest, &star_mag_brightest);

    // Work out radius of largest star on chart
    double largest_star_radius = get_star_size(s, star_mag_brightest) * (s->dpi / s->mm);
    if (largest_star_radius > s->mag_size_maximum_permitted) {
        char buffer[LSTR_LENGTH];
        snprintf(buffer, LSTR_LENGTH,
                 "Reducing size of largest star on chart <%s> from %.2f mm to %.2f mm.",
                 s->output_filename, largest_star_radius, s->mag_size_maximum_permitted);
        stch_report(buffer);
        s->mag_size_norm *= s->mag_size_maximum_permitted / largest_star_radius;

        largest_star_radius = get_star_size(s, star_mag_brightest) * (s->dpi / s->mm);
    }

    // Now actually draw the stars onto the canvas
    const int label_counter = plot_stars_draw(s, page, stars_data_file, &tiles);

    // Close the binary stars_data_file listing all the stars
    fclose(stars_data_file);

    // Free up tiling hierarchy information
    free_binary_star_catalogue_headers(&tiles);

    // print debugging message
    if (DEBUG) {
        char buffer[LSTR_LENGTH];
        snprintf(buffer, LSTR_LENGTH, "Displayed %d stars and %d star labels.", star_counter, label_counter);
        stch_log(buffer);
        snprintf(buffer, LSTR_LENGTH, "Star magnitudes range from %.3f to %.3f.",
                 star_mag_brightest, star_mag_faintest);
        stch_log(buffer);
        snprintf(buffer, LSTR_LENGTH, "Largest star has a radius of %.3f mm.",
                 largest_star_radius);
        stch_log(buffer);
    }
}

//! draw_magnitude_key - Draw a legend underneath the star chart showing the mapping between sizes of splodge and
//! the magnitude of the star.
//! \param [in|out] s - A <chart_config> structure defining the properties of the star chart to be drawn.
//! \param [in] legend_y_pos - The vertical pixel position of the top of the next legend to go under the star chart.

double draw_magnitude_key(chart_config *s, const double legend_y_pos) {
    // The width of the text saying "Magnitude scale:"
    const double w_tag = 3.8 * s->font_size;

    // The width of each item in the magnitude key
    const double w_item = 1.5 * s->font_size;

    // Round mag_min up to the nearest multiple of <mag_step>
    const double mag_min_rounded = floor(s->mag_min / s->mag_step) * s->mag_step;

    // The number of items in the magnitude key
    const int n_items = (int) ceil((mag_min_rounded - s->mag_highest) / s->mag_step);

    // The number of columns we can fit in the magnitude key, spanning the full width of the star chart
    int n_columns = (int) floor((s->width - s->legend_right_column_width - w_tag) / w_item);
    if (n_columns < 1) n_columns = 1;
    if (n_columns > n_items + 1) n_columns = n_items + 1;

    // Work out how many rows we need
    const int n_rows = (int) ceil((n_items + 1.0) / n_columns);

    // Positions of the corners of the magnitude key on the canvas
    const double y0 = legend_y_pos;
    const double y1 = y0 - 0.4;
    const double x1 = s->canvas_offset_x + (s->width - s->legend_right_column_width) / 2;
    const double xw = w_tag + w_item * n_columns;

    double x = x1 - xw / 2, x_left;
    char line[FNAME_LENGTH];
    cairo_text_extents_t extents;

    s->magnitude_key_rows = n_rows;

    // Reset font weight
    cairo_select_font_face(s->cairo_draw, s->font_family, CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_NORMAL);

    // Write the heading next to the magnitude key
    const char *heading = "Magnitude scale:";

    cairo_set_source_rgb(s->cairo_draw, 0, 0, 0);
    cairo_set_font_size(s->cairo_draw, 3.6 * s->mm * s->font_size);
    cairo_text_extents(s->cairo_draw, heading, &extents);
    cairo_move_to(s->cairo_draw,
                  (x + w_tag / 2) * s->cm - extents.width / 2 - extents.x_bearing,
                  y1 * s->cm - extents.height / 2 - extents.y_bearing
    );
    cairo_show_text(s->cairo_draw, heading);

    x += w_tag;

    x_left = x;

    // Loop over each magnitude bin in turn
    for (int i = 0; i <= n_items; i++) {
        const double magnitude = mag_min_rounded - i * s->mag_step;

        // Calculate the radius of this star on tha canvas
        const double size = get_star_size(s, magnitude);

        const double x_pos = x_left + (i % n_columns) * w_item;
        const double y_pos = y1 + floor(i / n_columns) * 0.8;
        //if (size > (y0-y1)) continue;

        // Draw a splodge representing a star of a particular magnitude
        cairo_new_path(s->cairo_draw);
        cairo_arc(s->cairo_draw, x_pos * s->cm, y_pos * s->cm, size * s->dpi, 0, 2 * M_PI);
        cairo_fill(s->cairo_draw);

        // Write the magnitude value next to it
        snprintf(line, 1024, "%.1f", magnitude);
        cairo_text_extents(s->cairo_draw, line, &extents);
        cairo_move_to(s->cairo_draw,
                      (x_pos + 0.1) * s->cm + size * 1.25 * s->dpi - extents.x_bearing,
                      y_pos * s->cm - extents.height / 2 - extents.y_bearing
        );
        cairo_show_text(s->cairo_draw, line);
    }

    const double new_bottom_to_legend_items = y0 + 0.2 + 0.8 * s->magnitude_key_rows;
    return new_bottom_to_legend_items;
}
