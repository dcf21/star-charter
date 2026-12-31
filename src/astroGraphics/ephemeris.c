// ephemeris.c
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
#include "astroGraphics/solarSystem.h"
#include "astroGraphics/stars.h"
#include "ephemCalc/jpl.h"
#include "ephemCalc/orbitalElements.h"
#include "coreUtils/asciiDouble.h"
#include "coreUtils/errorReport.h"
#include "mathsTools/julianDate.h"
#include "mathsTools/precession.h"
#include "mathsTools/projection.h"
#include "mathsTools/sphericalTrig.h"
#include "settings/chart_config.h"
#include "vectorGraphics/arrowDraw.h"
#include "vectorGraphics/lineDraw.h"
#include "vectorGraphics/cairo_page.h"
#include "vectorGraphics/label_arranger.h"

//! distance_sort_compare - Comparator function for sorting ephemerides by distance
//! @param [in] a - First record to compare
//! @param [in] b - Second record to compare
//! @return - Comparison outcome
static int distance_sort_compare(const void *a, const void *b) {
    const distance_sort *item_a = (distance_sort *) a;
    const distance_sort *item_b = (distance_sort *) b;

    // Reverse sort: put most distant object first
    if (item_a->distance > item_b->distance) return -1;
    if (item_a->distance < item_b->distance) return 1;
    return 0;
}

//! ephemeris_compute_point - Compute the position of a solar system object at a single point in time
//! \param [out] out - The <ephemeris_point> structure to populate
//! \param [in] body_id - The ID of the solar system object
//! \param [in] jd - The Julian day number at which to compute the object's position
//! \param [in] output_coordinates - If <SW_COORDS_EPHEMERIS_RADEC>, then return RA, Dec. If
//! <SW_COORDS_EPHEMERIS_SOLAR>, then the position of the object is computed relative to the moving Sun.
//! \param [in] jd_central - If <SW_COORDS_EPHEMERIS_SOLAR> is selected, this is the epoch at which the Sun's position
//! is to be used as the origin.
//! \param [in] do_topocentric_correction - Boolean indicating whether to apply topocentric correction to (ra, dec)
//! \param [in] topocentric_latitude - Latitude (deg) of observer on Earth, if topocentric correction is applied.
//! \param [in] topocentric_longitude - Longitude (deg) of observer on Earth, if topocentric correction is applied.

static void ephemeris_compute_point(ephemeris_point *out, const int body_id, const double jd,
                                    const int output_coordinates, const double jd_central,
                                    const int do_topocentric_correction,
                                    const double topocentric_latitude, const double topocentric_longitude) {
    // Compute the object's position (J2000 coordinates)
    double x, y, z, ra, dec, magnitude, phase, angular_size, physical_size, albedo;
    double sun_distance, earth_distance, theta_oes, theta_eso;
    double ecliptic_longitude_j2000, ecliptic_latitude_j2000, longitude_diff;

    jpl_computeEphemeris(body_id, jd, &x, &y, &z,
                         &ra, &dec, &magnitude, &phase, &angular_size, &physical_size,
                         &albedo, &sun_distance, &earth_distance, &theta_oes, &theta_eso,
                         &ecliptic_longitude_j2000, &ecliptic_latitude_j2000,
                         &longitude_diff, epoch_j2000,
                         do_topocentric_correction,
                         topocentric_latitude, topocentric_longitude
    );

    // Work out the Sun's position, and the direction to the Sun
    double ra_sun_epoch_hr, dec_sun_epoch_deg, ra_sun_0_hr, dec_sun_0_deg;
    sun_pos_approx(jd, &ra_sun_epoch_hr, &dec_sun_epoch_deg);
    sun_pos_approx(jd_central, &ra_sun_0_hr, &dec_sun_0_deg);
    const double pa_from_sun = position_angle(
        ra_sun_epoch_hr * M_PI / 12, dec_sun_epoch_deg * M_PI / 180, ra, dec);
    const double pa_to_sun = position_angle(
        ra, dec, ra_sun_epoch_hr * M_PI / 12, dec_sun_epoch_deg * M_PI / 180);

    // If requested, re-project the object's position
    if (output_coordinates == SW_COORDS_EPHEMERIS_SOLAR) {
        const double solar_separation = angDist_RADec(
            ra_sun_epoch_hr * M_PI / 12, dec_sun_epoch_deg * M_PI / 180, ra, dec);

        double ra_new, dec_new;
        inv_position_angle(ra_sun_0_hr * M_PI / 12, dec_sun_0_deg * M_PI / 180,
                           pa_from_sun, solar_separation, &ra_new, &dec_new);
        ra = ra_new;
        dec = dec_new;
    }

    // Store this data point
    out->jd = jd;
    out->ra = fmod(ra + 20 * M_PI, 2 * M_PI); // radians; J2000
    out->dec = dec; // radians; J2000
    out->mag = magnitude; // 0-1
    out->phase = phase;
    out->angular_size = angular_size; // diameter; arcseconds
    out->sun_pa = pa_to_sun; // radians
    out->earth_distance = earth_distance; // AU
    out->text_label = NULL;
    out->sub_month_label = 0;
}

//! ephemerides_fetch - Fetch the ephemeris data for solar system objects to be plotted on a star chart
//! \param [out] ephemeris_data_out - Output data structure to contain ephemeris data.
//! \param [out] ephemeris_data_sort_order - Output data structure, sorting ephemerides by distance.
//! \param [in] ephemeris_count - The number of ephemeris tracks to compute
//! \param [in] ephemeris_definitions - The definition strings of the ephemerides, of the form <bodyId>,<jdMin>,<jdMax>
//! \param [in] jd_step - The time resolution to use when computing the ephemeris tracks
//! \param [in] output_coordinates - If <SW_COORDS_EPHEMERIS_RADEC>, then return RA, Dec. If
//! <SW_COORDS_EPHEMERIS_SOLAR>, then the positions of objects are computed relative to the moving Sun, whose static
//! position at epoch `s->julian_date` is used as the origin. This is useful for showing the paths of planets close to
//! the horizon at sunset on a range of evenings, but will give nonsense results otherwise.
//! \param [in] jd_central - If <SW_COORDS_EPHEMERIS_SOLAR> is selected, this is the epoch `s->julian_date` at which
//! the Sun's position is to be used as the origin.
//! \param [in] do_topocentric_correction - Boolean indicating whether to apply topocentric correction to (ra, dec)
//! \param [in] topocentric_latitude - Latitude (deg) of observer on Earth, if topocentric correction is applied.
//! \param [in] topocentric_longitude - Longitude (deg) of observer on Earth, if topocentric correction is applied.

int ephemerides_fetch(ephemeris **ephemeris_data_out, distance_sort **ephemeris_data_sort_order,
                      const int ephemeris_count,
                      const char (*ephemeris_definitions)[N_TRACES_MAX][FNAME_LENGTH],
                      const double jd_step, const int output_coordinates, const double jd_central,
                      const int do_topocentric_correction,
                      const double topocentric_latitude, const double topocentric_longitude) {
    int total_ephemeris_points = 0;

    // Allocate storage for the ephemeris of each solar system object
    (*ephemeris_data_out) = (ephemeris *) malloc(ephemeris_count * sizeof(ephemeris));
    (*ephemeris_data_sort_order) = (distance_sort *) malloc(ephemeris_count * sizeof(distance_sort));
    if (((*ephemeris_data_out) == NULL) || ((*ephemeris_data_sort_order) == NULL)) {
        stch_fatal(__FILE__, __LINE__, "Malloc fail.");
        exit(1);
    }

    // Loop over each of the solar system objects we are plotting tracks for
    for (int i = 0; i < ephemeris_count; i++) {
        // Fetch the string definition, passed by the user
        // For example: jupiter,2458849.5,2459216.5
        const char *trace_definition = (*ephemeris_definitions)[i];

        // Extract object name, jd_min and jd_max from trace definition string
        const char *in_scan = trace_definition;
        char object_id[FNAME_LENGTH], buffer[FNAME_LENGTH];

        // Read object name into <object_id>
        str_comma_separated_list_scan(&in_scan, object_id, sizeof(object_id));
        snprintf((*ephemeris_data_out)[i].obj_id, FNAME_LENGTH, "%s", object_id);
        const int body_id = orbitalElements_searchBodyIdByObjectName(object_id);
        (*ephemeris_data_out)[i].is_comet = (body_id >= COMETS_OFFSET);

        // Check that object name was recognised
        if (body_id < 0) {
            char msg[LSTR_LENGTH];
            snprintf(msg, FNAME_LENGTH, "Unrecognised object name <%s>", object_id);
            stch_fatal(__FILE__, __LINE__, msg);
            exit(1);
        }

        // Read starting Julian day number into (*ephemeris_data_out)[i].jd_start
        str_comma_separated_list_scan(&in_scan, buffer, sizeof(buffer));
        const double jd_start = get_float(buffer, NULL);
        (*ephemeris_data_out)[i].jd_start = jd_start;

        // Read ending Julian day number into (*ephemeris_data_out)[i].jd_end
        str_comma_separated_list_scan(&in_scan, buffer, sizeof(buffer));
        const double jd_end = get_float(buffer, NULL);
        (*ephemeris_data_out)[i].jd_end = jd_end;

        // Sample planet's movement every 12 hours
        (*ephemeris_data_out)[i].jd_step = jd_step;

        const double ephemeris_duration = jd_end - jd_start; // days

        // Generous estimate of how many lines we expect ephemerisCompute to return
        const double point_count_dbl = 2 + ephemeris_duration / jd_step;

        // Check that time range is sensible
        if ((jd_start < -1e8) || (jd_start > 1e8) || (!gsl_finite(jd_start))) {
            char msg[LSTR_LENGTH];
            snprintf(msg, FNAME_LENGTH, "Invalid value of <jd_start> for ephemeris: %.12g.", jd_start);
            stch_fatal(__FILE__, __LINE__, msg);
            exit(1);
        }
        if ((jd_end < -1e8) || (jd_end > 1e8) || (!gsl_finite(jd_end))) {
            char msg[LSTR_LENGTH];
            snprintf(msg, FNAME_LENGTH, "Invalid value of <jd_end> for ephemeris: %.12g.", jd_end);
            stch_fatal(__FILE__, __LINE__, msg);
            exit(1);
        }
        if (jd_start >= jd_end) {
            char msg[LSTR_LENGTH];
            snprintf(msg, FNAME_LENGTH,
                     "Ephemeris has time range JD %.12g -> %.12g; end date must be later than the start date.",
                     jd_start, jd_end);
            stch_fatal(__FILE__, __LINE__, msg);
            exit(1);
        }
        if ((point_count_dbl < 0) || (point_count_dbl > 1e7) || (!gsl_finite(point_count_dbl))) {
            char msg[LSTR_LENGTH];
            snprintf(msg, FNAME_LENGTH, "Invalid point count for ephemeris: %g (max 1e7).", point_count_dbl);
            stch_fatal(__FILE__, __LINE__, msg);
            exit(1);
        }

        // Store the point count as an integer, now that we know if has a safe value
        const int point_count = (int) point_count_dbl;
        (*ephemeris_data_out)[i].point_count = point_count;

        // Keep track of the brightest magnitude and largest angular size of the object
        (*ephemeris_data_out)[i].brightest_magnitude = 999;
        (*ephemeris_data_out)[i].minimum_phase = 1;
        (*ephemeris_data_out)[i].maximum_angular_size = 0;

        // Allocate data to hold the ephemeris
        (*ephemeris_data_out)[i].data = (ephemeris_point *) malloc(
            (*ephemeris_data_out)[i].point_count * sizeof(ephemeris_point)
        );
        if ((*ephemeris_data_out)[i].data == NULL) {
            stch_fatal(__FILE__, __LINE__, "Malloc fail.");
            exit(1);
        }

        // Loop over points in the ephemeris
        for (int line_counter = 0; line_counter < point_count; line_counter++) {
            const double jd = jd_start + line_counter * jd_step;
            if (jd > jd_end) {
                // Throw an error if we got no data
                if (line_counter == 0) {
                    stch_fatal(__FILE__, __LINE__, "ephemeris-compute-de4xx returned no data");
                    exit(1);
                }

                // Record how many lines of data were returned from ephemeris-compute-de430
                (*ephemeris_data_out)[i].point_count = line_counter;

                // Ended
                break;
            }

            // Compute the object's position, and store this data point into (*ephemeris_data_out)
            ephemeris_compute_point(&(*ephemeris_data_out)[i].data[line_counter], body_id, jd,
                                    output_coordinates, jd_central, do_topocentric_correction,
                                    topocentric_latitude, topocentric_longitude);

            const double ra = (*ephemeris_data_out)[i].data[line_counter].ra;
            const double dec = (*ephemeris_data_out)[i].data[line_counter].dec;
            const double magnitude = (*ephemeris_data_out)[i].data[line_counter].mag;
            const double phase = (*ephemeris_data_out)[i].data[line_counter].phase;
            const double angular_size = (*ephemeris_data_out)[i].data[line_counter].angular_size;

            // Warn about non-finite ephemeris data points
            if ((!gsl_finite(ra)) || (!gsl_finite(dec))) {
                char msg[LSTR_LENGTH];
                sprintf(msg, "Non-finite RA/Dec point detected within ephemeris for <%s> at time <%.2f>. "
                        "This point may be outside the time span of the selected DE4xx ephemeris.",
                        object_id, jd);
                stch_error(msg);
            }

            // Keep track of maximum values
            if (magnitude < (*ephemeris_data_out)[i].brightest_magnitude) {
                (*ephemeris_data_out)[i].brightest_magnitude = magnitude;
            }

            if (phase < (*ephemeris_data_out)[i].minimum_phase) {
                (*ephemeris_data_out)[i].minimum_phase = phase; // 0-1
            }

            if (angular_size > (*ephemeris_data_out)[i].maximum_angular_size) {
                (*ephemeris_data_out)[i].maximum_angular_size = angular_size; // diameter; arcseconds
            }
        }

        // Compute the object's position at doubling time intervals after the end of the track, so that arrow heads
        // can point in the direction the object travels next, even if the track changes direction sharply at its end
        const double jd_last = (*ephemeris_data_out)[i].data[(*ephemeris_data_out)[i].point_count - 1].jd;
        for (int j = 0; j < EPHEMERIS_POINTS_AFTER_END; j++) {
            const double jd_offset = 0.1 * jd_step * gsl_pow_int(2, j);
            ephemeris_compute_point(&(*ephemeris_data_out)[i].points_after_end[j], body_id, jd_last + jd_offset,
                                    output_coordinates, jd_central, do_topocentric_correction,
                                    topocentric_latitude, topocentric_longitude);
        }

        // Populate data structure for sorting objects by distance
        (*ephemeris_data_sort_order)[i].index = i;
        if (point_count > 0) {
            (*ephemeris_data_sort_order)[i].distance = (*ephemeris_data_out)[i].data[0].earth_distance;
        } else {
            (*ephemeris_data_sort_order)[i].distance = GSL_NAN;
        }

        // Keep tally of the sum total number of points in all ephemerides
        total_ephemeris_points += (*ephemeris_data_out)[i].point_count;
    }

    // Sort the ephemerides by distance
    qsort(*ephemeris_data_sort_order, ephemeris_count, sizeof(distance_sort), distance_sort_compare);

    // Return total number of points in all ephemerides
    return total_ephemeris_points;
}


//! ephemeris_list_free - Free memory allocated to store an array of ephemerides for solar system objects
//! \param [in|out] ephemeris_list - The array of ephemerides to free, which is set to NULL
//! \param [in] ephemeris_count - The number of ephemerides in the array

static void ephemeris_list_free(ephemeris **ephemeris_list, const int ephemeris_count) {
    if (*ephemeris_list == NULL) return;
    for (int i = 0; i < ephemeris_count; i++) {
        ephemeris *e = &(*ephemeris_list)[i];
        if (e->data == NULL) continue;

        // Free the text labels attached to points along this ephemeris
        for (int j = 0; j < e->point_count; j++) free(e->data[j].text_label);
        free(e->data);
    }
    free(*ephemeris_list);
    *ephemeris_list = NULL;
}

//! ephemerides_free - Free memory allocated to store ephemeride data for solar system objects
//! \param [in|out] s - A <chart_config> structure defining the properties of the star chart to be drawn.

void ephemerides_free(chart_config *s) {
    ephemeris_list_free(&s->ephemeris_data, s->ephemeris_final_count);
    ephemeris_list_free(&s->solar_system_ephemeris_data, s->solar_system_final_count);
}

//! ephemerides_autoscale_show_config - Display the configuration settings chosen by the autoscaling logic
//! \param [in] s  - A <chart_config> structure defining the properties of the star chart to be drawn.

void ephemerides_autoscale_show_config(const chart_config *s) {
    char projection[FNAME_LENGTH], star_catalogue[FNAME_LENGTH];
    char buffer[LSTR_LENGTH];

    // Render name of projection to a string
    switch (s->projection) {
        case SW_PROJECTION_ALTAZ:
            strcpy(projection, "alt_az");
            break;
        case SW_PROJECTION_FLAT:
            strcpy(projection, "flat");
            break;
        case SW_PROJECTION_GNOMONIC:
            strcpy(projection, "gnomonic");
            break;
        case SW_PROJECTION_PETERS:
            strcpy(projection, "peters");
            break;
        case SW_PROJECTION_SPHERICAL:
            strcpy(projection, "sphere");
            break;
        case SW_PROJECTION_STEREOGRAPHIC:
            strcpy(projection, "stereographic");
            break;
        case SW_PROJECTION_MULTILATITUDE:
            strcpy(projection, "multilatitude");
            break;
        default:
            strcpy(projection, "????");
            break;
    }

    // Render the name of the star catalogue to use to a string
    switch (s->star_catalogue) {
        case SW_CAT_HIP:
            strcpy(star_catalogue, "hipparcos");
            break;
        case SW_CAT_YBSC:
            strcpy(star_catalogue, "ybsc");
            break;
        case SW_CAT_HD:
            strcpy(star_catalogue, "hd");
            break;
        default:
            strcpy(star_catalogue, "????");
            break;
    }

    snprintf(buffer, LSTR_LENGTH, "\n\
# Parameters set by <ephemerides_autoscale_plot>\n\
projection=%s  # %s\n\
ra_central=%.6f  # %s\n\
dec_central=%.6f  # %s\n\
angular_width=%.6f  # %s\n\
aspect=%.6f  # %s\n\
mag_min=%.6f  # %s\n\
mag_max=%.6f  # %s\n\
dso_mag_min=%.6f  # %s\n\
dso_names=%d  # %s\n\
minimum_star_count=%d  # %s\n\
star_catalogue=%s  # %s\n\
star_flamsteed_labels=%d  # %s\n\
star_bayer_labels=%d  # %s\n\
constellation_names=%d  # %s\n\
star_catalogue_numbers=%d  # %s\n\
maximum_star_label_count=%d  # %s\n\
",
             projection, (s->projection_is_set) ? "Manually set" : "Automatic",
             s->ra0, (s->ra0_is_set) ? "Manually set" : "Automatic",
             s->dec0, (s->dec0_is_set) ? "Manually set" : "Automatic",
             s->angular_width, (s->angular_width_is_set) ? "Manually set" : "Automatic",
             s->aspect, (s->aspect_is_set) ? "Manually set" : "Automatic",
             s->mag_min, (s->mag_min_is_set) ? "Manually set" : "Automatic",
             s->mag_max, (s->mag_max_is_set) ? "Manually set" : "Automatic",
             s->dso_mag_min, (s->dso_mag_min_is_set) ? "Manually set" : "Automatic",
             s->dso_names, (s->dso_names_is_set) ? "Manually set" : "Automatic",
             s->minimum_star_count, (s->minimum_star_count_is_set) ? "Manually set" : "Automatic",
             star_catalogue, (s->star_catalogue_is_set) ? "Manually set" : "Automatic",
             s->star_flamsteed_labels, (s->star_flamsteed_labels_is_set) ? "Manually set" : "Automatic",
             s->star_bayer_labels, (s->star_bayer_labels_is_set) ? "Manually set" : "Automatic",
             s->constellation_names, (s->constellation_names_is_set) ? "Manually set" : "Automatic",
             s->star_catalogue_numbers, (s->star_catalogue_numbers_is_set) ? "Manually set" : "Automatic",
             s->maximum_star_label_count, (s->maximum_star_label_count_is_set) ? "Manually set" : "Automatic"
    );
    stch_log(buffer);
}

//! ephemerides_autoscale_plot - Automatically scale plot to contain all of the computed ephemeris tracks
//! \param [in|out] s - A <chart_config> structure defining the properties of the star chart to be drawn.
//! \param [in] total_ephemeris_points - The total number of data points across all of the ephemeris tracks

void ephemerides_autoscale_plot(chart_config *s, const int total_ephemeris_points) {
    int i, j;

    // If we have no ephemerides, do not attempt autoscaling
    if (s->ephemeris_final_count < 1) {
        if (s->ephemeris_autoscale) {
            stch_error("Plot autoscaling failure: there are no ephemerides to autoscale to.");
        }
        return;
    }

    // Track the sky coverage of each ephemeris in RA and Dec (epoch <s->ra_dec_epoch>)
    // Create a coarse grid of RA and Declination where we set Boolean flags for whether the solar system object passes
    // through each cell.
    const int ra_bins = 24 * 16;
    const int dec_bins = 18 * 16;
    int *ra_usage = (int *) malloc(ra_bins * sizeof(int)); // Epoch <s->ra_dec_epoch>
    int *dec_usage = (int *) malloc(dec_bins * sizeof(int)); // Epoch <s->ra_dec_epoch>

    // Zero map of sky coverage
    for (i = 0; i < ra_bins; i++) ra_usage[i] = 0;
    for (i = 0; i < dec_bins; i++) dec_usage[i] = 0;

    // For the purposes of working out minimal sky area encompassing all ephemerides, we concatenate all ephemerides
    // into a single big array. Radians; epoch <s->ra_dec_epoch>.
    double *ra_list = (double *) malloc(total_ephemeris_points * sizeof(double)); // radians; <s->ra_dec_epoch>
    double *dec_list = (double *) malloc(total_ephemeris_points * sizeof(double)); // radians; <s->ra_dec_epoch>
    int total_valid_points = 0;

    // Loop over all the ephemeris tracks we have computed, and populate the grids <ra_usage> and <dec_usage> with all
    // the cells that any of the moving objects visited
    for (i = j = 0; i < s->ephemeris_final_count; i++)
        for (int k = 0; k < s->ephemeris_data[i].point_count; j++, k++) {
            // Convert J2000 position into epoch <s->ra_dec_epoch>
            const double ra_j2000 = s->ephemeris_data[i].data[k].ra; // J2000; radians
            const double dec_j2000 = s->ephemeris_data[i].data[k].dec; // J2000; radians
            double ra_epoch, dec_epoch;

            ra_dec_from_j2000(ra_j2000, dec_j2000, s->ra_dec_epoch, &ra_epoch, &dec_epoch);

            // Populate the big list of all ephemeris data points
            ra_list[j] = ra_epoch; // radians; epoch <s->ra_dec_epoch>
            dec_list[j] = dec_epoch; // radians; epoch <s->ra_dec_epoch>

            if ((!gsl_finite(ra_list[j])) || (!gsl_finite(dec_list[j]))) {
                char msg[LSTR_LENGTH];
                sprintf(msg, "Non-finite RA/Dec point detected within ephemeris for <%s> at time <%.2f>. "
                        "This point may be outside the time span of the selected DE4xx ephemeris.",
                        s->ephemeris_data[i].obj_id, s->ephemeris_data[i].data[k].jd);
                stch_error(msg);
            }

            // Work out which grid cell this ephemeris point falls within in the grids <ra_usage> and <dec_usage>
            const int ra_bin = (int) (ra_list[j] / (2 * M_PI) * ra_bins);
            const int dec_bin = (int) ((dec_list[j] + (M_PI / 2)) / M_PI * dec_bins);

            if ((ra_bin < 0) || (ra_bin >= ra_bins) || (dec_bin < 0) || (dec_bin >= dec_bins)) {
                char msg[LSTR_LENGTH];
                sprintf(msg, "RA/Dec bin (%d,%d) is outside allowed range.", ra_bin, dec_bin);
                stch_error(msg);
                continue;
            }

            // Mark this point on the map of usage of RA and Dec
            ra_usage[ra_bin] = 1;
            dec_usage[dec_bin] = 1;
            total_valid_points++;
            // printf("pt %4d: %.3f %.3f\n", j, ra_list[j] * 12 / M_PI, dec_list[j] * 180 / M_PI);
        }

    // Work out centroid on the sky of all ephemeris data points
    double ra_centroid, dec_centroid; // radians; <s->ra_dec_epoch>
    find_mean_position(&ra_centroid, &dec_centroid, ra_list, dec_list, total_ephemeris_points);
    // printf("centroid: %.3f %.3f\n", ra_centroid * 12 / M_PI, dec_centroid * 180 / M_PI);

    if ((!gsl_finite(ra_centroid)) || (!gsl_finite(dec_centroid))) {
        stch_error("Non-finite RA/Dec centroid");
        goto clean_up;
    }

    if (total_valid_points < 1) {
        stch_error("No valid ephemeris points to autoscale around");
        goto clean_up;
    }

    // Work out which bin the centroid falls within
    const int ra_centre_bin = (int) (ra_centroid / (2 * M_PI) * ra_bins);
    // int dec_centre_bin = (int) ((dec_centroid + (M_PI / 2)) / M_PI * dec_bins);

    // Find the RA opposite in the sky to the centroid of all ephemeris
    const double ra_anti_centre = ra_centroid + M_PI;
    //double dec_anti_centre = -dec_centroid;

    // Work out which bin of RA/Dec coverage the opposite point falls within
    int ra_anti_centre_bin = (int) (ra_anti_centre / (2 * M_PI) * ra_bins);
    //int dec_anti_centre_bin = (int) ((dec_anti_centre + (M_PI / 2)) / M_PI * dec_bins);

    // Make sure that this falls within the range of the array <ra_usage> (since RA wraps around from 0 to 2pi).
    while (ra_anti_centre_bin < 0) ra_anti_centre_bin += ra_bins;
    while (ra_anti_centre_bin >= ra_bins) ra_anti_centre_bin -= ra_bins;

    // Peel back sky coverage east and west from anti-centre until an ephemeris is reached

    // Find minimum RA used, wrapping around the RA=24h
    int ra_bin_min = (ra_anti_centre_bin + 1) % ra_bins;
    while (!ra_usage[ra_bin_min]) {
        // If we reach the centroid of the chart, something has gone wrong
        if (ra_bin_min == ra_centre_bin) {
            if (s->ephemeris_autoscale) {
                stch_error("Plot autoscaling failure: could not determine minimum RA for plot.");
            }
            s->ephemeris_autoscale = 0;
            break;
        }
        ra_bin_min = (ra_bin_min + 1) % ra_bins;
    }

    // Find maximum RA used, wrapping around the RA=24h
    int ra_bin_max = ra_anti_centre_bin;
    while (!ra_usage[ra_bin_max]) {
        // If we reach the centroid of the chart, something has gone wrong
        if (ra_bin_max == ra_centre_bin) {
            if (s->ephemeris_autoscale) {
                stch_error("Plot autoscaling failure: could not determine maximum RA for plot.");
            }
            s->ephemeris_autoscale = 0;
            break;
        }
        ra_bin_max = (ra_bin_max + ra_bins - 1) % ra_bins;
    }

    // Find southernmost declination used
    int dec_bin_min = 0;
    while (!dec_usage[dec_bin_min]) {
        // If we reach the centroid of the chart, something has gone wrong
        if (dec_bin_min == dec_bins - 1) {
            if (s->ephemeris_autoscale) {
                stch_error("Plot autoscaling failure: could not determine minimum declination for plot.");
            }
            s->ephemeris_autoscale = 0;
            break;
        }
        dec_bin_min++;
    }

    // Find northernmost declination used
    int dec_bin_max = dec_bins - 1;
    while (!dec_usage[dec_bin_max]) {
        // If we reach the centroid of the chart, something has gone wrong
        if (dec_bin_max == 0) {
            if (s->ephemeris_autoscale) {
                stch_error("Plot autoscaling failure: could not determine maximum declination for plot.");
            }
            s->ephemeris_autoscale = 0;
            break;
        }
        dec_bin_max--;
    }

    // We have now fully determined the maximum limits of all the ephemerides, north, south, east and west.

    // Convert RA and Dec of the bounding box of the star chart from bin numbers back into angles
    const double ra_min = ra_bin_min * 24. / ra_bins; // hours
    double ra_max = (ra_bin_max + 1) * 24. / ra_bins; // hours ; ra_bin_max points to the last occupied bin
    const double dec_min = dec_bin_min * 180. / dec_bins - 90; // degrees
    const double dec_max = (dec_bin_max + 1) * 180. / dec_bins - 90; // degrees

    // Make sure that angles fall within range
    while (ra_max <= ra_min) ra_max += 24;
    while (ra_max > ra_min + 24) ra_max -= 24;
    // printf("RA %.4f %.4f; Dec %.4f %.4f\n", ra_min, ra_max, dec_min, dec_max);

    // Work out maximum angular size of the star chart we need
    double angular_width_base = gsl_max((ra_max - ra_min) * 180 / 12, dec_max - dec_min) * 1.15;

    // If star chart covers almost the whole sky, it may as well cover the entire sky
    if (angular_width_base > 350) angular_width_base = 360;

    // Report sky coverage
    if (DEBUG) {
        char message[FNAME_LENGTH];
        snprintf(message, FNAME_LENGTH, "  RA  range: %.1fh to %.1fh", ra_min, ra_max);
        stch_log(message);
        snprintf(message, FNAME_LENGTH, "  Dec range: %.1fd to %.1fd", dec_min, dec_max);
        stch_log(message);
        snprintf(message, FNAME_LENGTH, "  Ang width: %.1f deg", angular_width_base);
        stch_log(message);
    }

    // If plot is auto-scaling, set coordinates for the centre and the angular extent
    if (s->ephemeris_autoscale) {
        // Set magnitude limits
        for (i = 0; i < s->ephemeris_final_count; i++) {
            // Show stars two magnitudes fainter than target
            const double magnitude_margin = 2;

            // Limiting magnitude for stars
            if (!s->mag_min_is_set) {
                s->mag_min = gsl_max(
                    s->mag_min,
                    ceil((s->ephemeris_data[i].brightest_magnitude + magnitude_margin) / s->mag_step) *
                    s->mag_step
                );
            }

            // Limiting magnitude for deep sky objects
            if (!s->dso_mag_min_is_set) {
                s->dso_mag_min = gsl_max(4, s->mag_min + 1);
            }
        }

        // If we have very few stars, then extend magnitude limit to fainter stars
        if (!s->minimum_star_count_is_set) {
            s->minimum_star_count = s->maximum_star_count / 8;
        }

        // The coordinates of the centre of the star chart
        if ((!s->ra0_is_set) && (!s->dec0_is_set)) {
            s->ra0 = (ra_min + ra_max) / 2;
            s->dec0 = (dec_min + dec_max) / 2;

            // Make sure that RA is within range
            while (s->ra0 < 0) s->ra0 += 24;
            while (s->ra0 >= 24) s->ra0 -= 24;
        }

        // Decide what labels to show, based on how wide the area of sky we're showing
        if (!s->star_flamsteed_labels_is_set) s->star_flamsteed_labels = (int) (angular_width_base < 30);
        if (!s->star_bayer_labels_is_set) s->star_bayer_labels = (int) (angular_width_base < 70);
        if (!s->constellation_names_is_set) s->constellation_names = 1;

        if (angular_width_base < 8) {
            if (!s->star_catalogue_is_set) s->star_catalogue = SW_CAT_HIP;
            if (!s->star_catalogue_numbers_is_set) s->star_catalogue_numbers = 1;
            if (!s->maximum_star_label_count_is_set) s->maximum_star_label_count = 20;
        }

        // Decide scaling of constellation name labels
        if (!s->constellations_capitalise_is_set) {
            s->constellations_capitalise = (int) (angular_width_base < 55);
        }

        if (!s->constellations_label_size_is_set) {
            const double scaling_min = 50;
            const double scaling_max = 100;
            const double output_min = 0.85;
            const double output_max = 1.4;
            const double n = gsl_min(1., gsl_max(0., (angular_width_base - scaling_min) / (scaling_max - scaling_min)));

            const double label_size = output_max - n * (output_max - output_min);
            s->constellations_label_size = label_size;
        }

        // Set an appropriate projection
        if (angular_width_base > 110) {
            // Charts wider than 110 degrees should use a rectangular projection, not a gnomonic projection
            if (!s->projection_is_set) s->projection = SW_PROJECTION_FLAT;
            if (!s->angular_width_is_set) s->angular_width = angular_width_base;

            // Plots which cover the whole sky need to be huge...
            s->width *= 1.6;
            s->font_size *= 0.95;
            if (!s->mag_min_is_set) s->mag_min = gsl_min(s->mag_min, 6);
            if (!s->maximum_star_label_count_is_set) s->maximum_star_label_count = 25;
            if (!s->dso_names_is_set) s->dso_names = 0;

            // Normally use an aspect ratio of 0.5, but if RA span is large and Dec span small, go wide and thin
            if (!s->aspect_is_set) {
                s->aspect = gsl_min(0.5, fabs(dec_max - dec_min) / (fabs(ra_max - ra_min) * 180 / 12) * 1.8);
            }

            // Deal with tall narrow finder charts
            if (fabs(dec_max - dec_min) / (fabs(ra_max - ra_min) * 180 / 12) > 0.5) {
                if (!s->aspect_is_set) s->aspect = 1;
                s->width *= 0.7;
            }

            // Make sure that plot does not go outside the declination range -90 to 90
            if (!s->dec0_is_set) {
                double ang_height = angular_width_base * s->aspect;
                s->dec0 = gsl_max(s->dec0, -89 + ang_height / 2);
                s->dec0 = gsl_min(s->dec0, 89 - ang_height / 2);
            }
        } else {
            // Charts which cover less than 110 degrees should use a stereographic projection
            if (!s->projection_is_set) s->projection = SW_PROJECTION_STEREOGRAPHIC;

            // Pick an attractive aspect ratio for this chart
            if (!s->aspect_is_set) {
                s->aspect = ceil(fabs(dec_max - dec_min) / (fabs(ra_max - ra_min) * 180 / 12) * 10.) / 10.;
                if (s->aspect < 0.6) s->aspect = 0.6;
                if (s->aspect > 1.5) s->aspect = 1.5;
            }

            // Fix angular width to take account of the aspect ratio of the plotting area
            if (!s->angular_width_is_set) {
                double angular_width = gsl_max((ra_max - ra_min) * 180 / 12, (dec_max - dec_min) / s->aspect) * 1.1;
                if (angular_width > 350) angular_width = 360;
                s->angular_width = angular_width;
            }
        }
    }

clean_up:
    // Free up storage
    if (ra_list != NULL) free(ra_list);
    if (dec_list != NULL) free(dec_list);
    if (ra_usage != NULL) free(ra_usage);
    if (dec_usage != NULL) free(dec_usage);

    // If debugging, then display the configuration settings we chose
    if (DEBUG) {
        ephemerides_autoscale_show_config(s);
    }
}

//! ephemeris_find_label_point - Find the index of the point along an ephemeris track to which a label requested at
//! a particular epoch should be attached. This is the time point closest to the requested epoch (or the earlier of
//! two equally close points), provided that it is within 24 hours of the requested epoch. The time points along the
//! ephemeris track must be sorted into ascending order of JD, allowing a binary search.
//! \param [in] e - The ephemeris track to search
//! \param [in] jd_requested - The Julian day number at which a label is requested
//! \return - The index of the ephemeris point to attach the label to, or -1 if no point is within 24 hours

static int ephemeris_find_label_point(const ephemeris *e, const double jd_requested) {
    const int point_count = e->point_count;
    if (point_count < 1) return -1;

    // Binary search for the first point with JD >= jd_requested
    int lower = 0, upper = point_count;
    while (lower < upper) {
        const int mid = lower + (upper - lower) / 2;
        if (e->data[mid].jd < jd_requested) lower = mid + 1;
        else upper = mid;
    }

    // The closest point is either <lower> or the point before it. If equally close, prefer the earlier point.
    int index = lower;
    if ((index >= point_count) ||
        ((index > 0) && (fabs(jd_requested - e->data[index - 1].jd) <= fabs(jd_requested - e->data[index].jd)))) {
        index--;
    }

    // Only consider putting this label here is the JD matches to within 24 hours
    if (fabs(jd_requested - e->data[index].jd) >= 1) return -1;
    return index;
}

//! ephemerides_add_manual_text_labels - Add text labels at manually-specified points along the ephemeris tracks
//! (when the <ephemeris_epochs> setting has been supplied).
//! \param [in|out] s - A <chart_config> structure defining the properties of the star chart to be drawn.

void ephemerides_add_manual_text_labels(chart_config *s) {
    // Loop over all the ephemeris tracks we have computed, and add text labels
    for (int i = 0; i < s->ephemeris_final_count; i++) {
        const ephemeris *e = &s->ephemeris_data[i];

        // Clear any existing labels from this ephemeris track
        for (int line_counter = 0; line_counter < e->point_count; line_counter++) {
            free(e->data[line_counter].text_label);
            e->data[line_counter].text_label = NULL;
            e->data[line_counter].sub_month_label = 0;
        }

        // Loop over manually specified epochs to label, and find the ephemeris point each one attaches to
        for (int j = 0; j < s->ephemeris_epochs_final_count; j++) {
            const double jd_requested = get_float(s->ephemeris_epochs[j], NULL);
            const int index = ephemeris_find_label_point(e, jd_requested);

            // Warn if this label could not be placed on this ephemeris track
            if (index < 0) {
                char msg[LSTR_LENGTH];
                if ((e->point_count < 1) ||
                    (jd_requested < e->data[0].jd) || (jd_requested > e->data[e->point_count - 1].jd)) {
                    snprintf(msg, LSTR_LENGTH,
                             "Ephemeris label <%s> at JD %.6f not shown on track for <%s>, as it falls outside the "
                             "time span of the ephemeris.",
                             s->ephemeris_epoch_labels[j], jd_requested, e->obj_id);
                } else {
                    snprintf(msg, LSTR_LENGTH,
                             "Ephemeris label <%s> at JD %.6f not shown on track for <%s>, as there is no ephemeris "
                             "point within 24 hours of it.",
                             s->ephemeris_epoch_labels[j], jd_requested, e->obj_id);
                }
                stch_warning(msg);
                continue;
            }

            // If several labels attach to the same point, the first one requested takes precedence
            if (e->data[index].text_label != NULL) continue;

            // Attach requested label to this ephemeris point
            e->data[index].text_label = string_malloc_copy(s->ephemeris_epoch_labels[j]);
            e->data[index].sub_month_label = 0;
        }
    }
}

//! ephemerides_add_equally_spaced_text_labels - Add text labels at equally-spaced points along the ephemeris tracks
//! (when the <ephemeris_label_interval> setting has been supplied).
//! \param [in] s - A <chart_config> structure defining the properties of the star chart to be drawn.

void ephemerides_add_equally_spaced_text_labels(const chart_config *s) {
    // Loop over all the ephemeris tracks we have computed, and add text labels
    for (int i = 0; i < s->ephemeris_final_count; i++) {
        const ephemeris *e = &s->ephemeris_data[i];

        // Work out what spacing to use. Do not allow spacing less then ephemeris resolution, to prevent infinite loop
        const int ephemeris_label_interval_index = i % s->ephemeris_label_interval_final_count;
        const double label_spacing = gsl_max(fabs(s->ephemeris_label_interval[ephemeris_label_interval_index]),
                                             fabs(s->ephemeris_resolution));

        const int line_count = e->point_count;
        const double jd_min = e->data[0].jd;
        const double jd_max = e->data[line_count - 1].jd;
        const int j_max = (int) floor((jd_max - jd_min) / label_spacing);

        // Clear any existing labels from this ephemeris track
        for (int line_counter = 0; line_counter < line_count; line_counter++) {
            free(e->data[line_counter].text_label);
            e->data[line_counter].text_label = NULL;
            e->data[line_counter].sub_month_label = 0;
        }

        // Loop over equally-spaced epochs to label, and find the ephemeris point each one attaches to
        for (int j = 0; j <= j_max; j++) {
            const double jd_requested = jd_min + j * label_spacing;
            const int index = ephemeris_find_label_point(e, jd_requested);

            // Skip labels which don't fall on a point, or which attach to a point which is already labelled
            if ((index < 0) || (e->data[index].text_label != NULL)) continue;

            // Extract calendar date components for this ephemeris data point
            int year, month, day, hour, minute, status = 0;
            double second;
            inv_julian_day(e->data[index].jd, &year, &month, &day, &hour, &minute, &second, &status,
                           temp_err_string);

            // Abort on error
            if (status) {
                stch_error(temp_err_string);
                continue;
            }

            // Create a text label for this point on the ephemeris track
            char label[FNAME_LENGTH] = "";

            // Use the format, e.g. 1 Jan
            snprintf(label, FNAME_LENGTH, "%d %.3s", day, get_month_name(month));

            e->data[index].text_label = string_malloc_copy(label);
            e->data[index].sub_month_label = 0;
        }
    }
}

//! ephemerides_add_automatic_text_labels - Add text labels at automatically-determined spacing along the ephemeris
//! tracks (when the <ephemeris_epochs> setting is not supplied).
//! \param [in] s - A <chart_config> structure defining the properties of the star chart to be drawn.

void ephemerides_add_automatic_text_labels(const chart_config *s) {
    // Loop over all the ephemeris tracks we have computed, and add text labels
    for (int i = 0; i < s->ephemeris_final_count; i++) {
        const double ephemeris_duration = s->ephemeris_data[i].jd_end - s->ephemeris_data[i].jd_start; // days

        const char *previous_label = "";
        int previous_day_of_month = -1;
        for (int line_counter = 0; line_counter < s->ephemeris_data[i].point_count; line_counter++) {
            const double jd = s->ephemeris_data[i].data[line_counter].jd;

            // Work out angular speed of object, to decide how often to write labels
            double angular_speed = 1e6; // radians per day
            if (line_counter > 0) {
                angular_speed = angDist_RADec(s->ephemeris_data[i].data[line_counter - 1].ra,
                                              s->ephemeris_data[i].data[line_counter - 1].dec,
                                              s->ephemeris_data[i].data[line_counter].ra,
                                              s->ephemeris_data[i].data[line_counter].dec
                                ) / s->ephemeris_data[i].jd_step;
            }

            // Convert from radians/day to cm/day
            const double cm_per_radian = s->width / s->angular_width;
            const double angular_speed_cm_day = angular_speed * cm_per_radian;
            //printf("%10.6f / %10.6f / %10.6f\n", angular_speed, cm_per_radian, angular_speed_cm_day);

            // Extract calendar date components for this ephemeris data point
            int year, month, day, hour, minute, status = 0;
            double second;
            inv_julian_day(jd, &year, &month, &day, &hour, &minute, &second, &status, temp_err_string);

            // Abort on error
            if (status) {
                stch_error(temp_err_string);
                continue;
            }

            // Create a text label for this point on the ephemeris track
            char label[FNAME_LENGTH] = "";
            int sub_month_label = 0;

            if (day != previous_day_of_month) {
                if (previous_label[0] == '\0') {
                    if (day == 31) {
                        // Don't label the last day of December at the beginning of year-long ephemerides
                    } else {
                        // For the first label on an ephemeris, include the year, e.g. 1 Jan 2022
                        snprintf(label, FNAME_LENGTH, "%d %.3s %d",
                                 day, get_month_name(month), year);
                    }
                } else if (day > 1) {
                    if ((ephemeris_duration < 15) || (angular_speed_cm_day > 0.025)) {
                        // For ephemerides spanning less than a month, label every day
                        snprintf(label, FNAME_LENGTH, "%d", day); // Show day of month only
                        sub_month_label = 1;
                    } else if (((day % 7) == 0) && ((ephemeris_duration < 70) || (angular_speed_cm_day > 0.025 / 7))) {
                        // Within each month, place labels at weekly intervals
                        snprintf(label, FNAME_LENGTH, "%d", day); // Show day of month only
                        sub_month_label = 1;
                    }
                } else if (month == 1) {
                    // In January, and in the first label on an ephemeris, include the year
                    snprintf(label, FNAME_LENGTH, "%.3s %d", get_month_name(month), year); // e.g. Jan 2022
                } else {
                    // Omit the year in subsequent new months within the same year
                    snprintf(label, FNAME_LENGTH, "%.3s", get_month_name(month)); // e.g. Aug
                }
            }

            // Decide whether to show this label. Do so if we've just entered a new month.
            if ((label[0] != '\0') && (strncmp(label, previous_label, 3) != 0)) {
                s->ephemeris_data[i].data[line_counter].text_label = string_malloc_copy(label);
                s->ephemeris_data[i].data[line_counter].sub_month_label = sub_month_label;

                // Keep track of the previous label we have shown on this track, which we use to decide when to
                // display a next label
                previous_label = s->ephemeris_data[i].data[line_counter].text_label;
            }

            previous_day_of_month = day;
        }
    }
}

//! Penalty given to a label position from which the line to the labelled point crosses the ephemeris track, so that
//! the label would appear to belong to another part of the track. Large enough that such positions are only used if
//! no other position is acceptable.
#define EPHEMERIS_LABEL_CROSSING_PENALTY 1000

//! segments_cross - Test whether two line segments cross each other. Segments which only touch at an end point, or
//! which are parallel, are not counted as crossing.
//! \param [in] ax - The x coordinate of the start of the first segment
//! \param [in] ay - The y coordinate of the start of the first segment
//! \param [in] bx - The x coordinate of the end of the first segment
//! \param [in] by - The y coordinate of the end of the first segment
//! \param [in] cx - The x coordinate of the start of the second segment
//! \param [in] cy - The y coordinate of the start of the second segment
//! \param [in] dx - The x coordinate of the end of the second segment
//! \param [in] dy - The y coordinate of the end of the second segment
//! \return - Boolean indicating whether the two segments cross

static int segments_cross(const double ax, const double ay, const double bx, const double by,
                          const double cx, const double cy, const double dx, const double dy) {
    // The sign of each cross product tells us which side of one segment an end point of the other lies on. The
    // segments cross if the end points of each lie strictly on opposite sides of the other.
    const double d1 = (bx - ax) * (cy - ay) - (by - ay) * (cx - ax);
    const double d2 = (bx - ax) * (dy - ay) - (by - ay) * (dx - ax);
    const double d3 = (dx - cx) * (ay - cy) - (dy - cy) * (ax - cx);
    const double d4 = (dx - cx) * (by - cy) - (dy - cy) * (bx - cx);
    return (((d1 > 0) && (d2 < 0)) || ((d1 < 0) && (d2 > 0))) &&
           (((d3 > 0) && (d4 < 0)) || ((d3 < 0) && (d4 > 0)));
}

//! ephemeris_leader_crosses_track - Test whether the line from a labelled point on an ephemeris track to a possible
//! position for its label crosses the track, ignoring the two segments of the track which meet at the labelled
//! point. The track is taken to join each point within the plot area to the next point within the plot area, as it
//! is drawn by <plot_ephemeris>.
//! \param [in] s - A <chart_config> structure defining the properties of the star chart to be drawn.
//! \param [in] e - Pointer to ephemeris data we are plotting
//! \param [in] index - Index of the labelled point within <e>
//! \param [in] x_track - Tangent plane x coordinates of all the points along the ephemeris track; radians
//! \param [in] y_track - Tangent plane y coordinates of all the points along the ephemeris track; radians
//! \param [in] x_label - Tangent plane x coordinate of the possible label position; radians
//! \param [in] y_label - Tangent plane y coordinate of the possible label position; radians
//! \return - Boolean indicating whether the line to the label position crosses the track

static int ephemeris_leader_crosses_track(const chart_config *s, const ephemeris *e, const int index,
                                          const double *x_track, const double *y_track,
                                          const double x_label, const double y_label) {
    int previous = -1;
    for (int k = 0; k < e->point_count; k++) {
        // Ignore points which are not drawn, because they fall outside the plot area
        if ((!gsl_finite(x_track[k])) || (!gsl_finite(y_track[k])) ||
            (x_track[k] < s->x_min) || (x_track[k] > s->x_max) ||
            (y_track[k] < s->y_min) || (y_track[k] > s->y_max)) {
            continue;
        }

        // Test the segment from the previous drawn point to this one, unless it ends at the labelled point
        if ((previous >= 0) && (previous != index) && (k != index) &&
            segments_cross(x_track[index], y_track[index], x_label, y_label,
                           x_track[previous], y_track[previous], x_track[k], y_track[k])) {
            return 1;
        }
        previous = k;
    }
    return 0;
}

//! ephemeris_label_possible_positions - Make a list of possible positions for this text label.
//! \param [in] s  - A <chart_config> structure defining the properties of the star chart to be drawn.
//! \param [in] e - Pointer to ephemeris data we are plotting
//! \param [in] index - Index of this data point within <e>
//! \param [in] x_track - Tangent plane x coordinates of all the points along the ephemeris track; radians
//! \param [in] y_track - Tangent plane y coordinates of all the points along the ephemeris track; radians
//! \param [in] theta_deg - Position angle of the object's direction of travel, degrees
//! \param [in] is_first_label - Boolean indicating whether this is the first label that we've drawn
//! \param [in] tick_len_radians - Length of the tick mark at this label position, in radians
//! \param [out] priority - Priority of this text label
//! \param [out] must_display - Boolean indicating whether this text label must be displayed
//! \param [out] possible_positions - An array of four possible positions for this label. If the track is drawn,
//! positions from which the line to this point would cross the track are penalised, since the label would appear to
//! belong to another part of the track.

void ephemeris_label_possible_positions(const chart_config *s, const ephemeris *e, const int index,
                                        const double *x_track, const double *y_track, const double theta_deg,
                                        const int is_first_label, const double tick_len_radians,
                                        double *priority, int *must_display,
                                        label_position possible_positions[4]) {
    int h_align, v_align;
    const double theta_this = theta_deg * M_PI / 180;
    const double x = x_track[index];
    const double y = y_track[index];

    // Work out horizontal and vertical alignment of this label, based on the direction the ephemeris is
    // travelling in. From this, decide how the tick label text should be aligned relative to the end of the
    // tick marker.
    if (theta_deg < -135 - 22.5) {
        h_align = 0; // centre
        v_align = -1; // middle
    } else if (theta_deg < -90 - 22.5) {
        h_align = 1; // right
        v_align = -1;
    } else if (theta_deg < -45 - 22.5) {
        h_align = 1;
        v_align = 0;
    } else if (theta_deg < -22.5) {
        h_align = 1;
        v_align = 1;
    } else if (theta_deg < +22.5) {
        h_align = 0;
        v_align = 1;
    } else if (theta_deg < 45 + 22.5) {
        h_align = -1; // left
        v_align = 1;
    } else if (theta_deg < 90 + 22.5) {
        h_align = -1;
        v_align = 0;
    } else if (theta_deg < 135 + 22.5) {
        h_align = -1;
        v_align = -1;
    } else {
        h_align = 0;
        v_align = -1;
    }

    // Offer the renderer four possible positions where the tick text can be placed

    // Two points, one on either end of the tick marker
    const double label_gap_1 = 1.5;
    const double xp_a = x + label_gap_1 * tick_len_radians * sin(theta_this);
    const double yp_a = y - label_gap_1 * tick_len_radians * cos(theta_this);
    const double xp_b = x - label_gap_1 * tick_len_radians * sin(theta_this);
    const double yp_b = y + label_gap_1 * tick_len_radians * cos(theta_this);

    // Two further points, also on either end of the tick marker, but this time further out
    const double label_gap_2 = 1.85;
    const double xp_c = x + label_gap_2 * tick_len_radians * sin(theta_this);
    const double yp_c = y - label_gap_2 * tick_len_radians * cos(theta_this);
    const double xp_d = x - label_gap_2 * tick_len_radians * sin(theta_this);
    const double yp_d = y + label_gap_2 * tick_len_radians * cos(theta_this);

    // Prioritise labels at start of years and quarters
    if (s->must_show_all_ephemeris_labels || is_first_label) {
        (*priority) = 0;
        (*must_display) = 1;
    } else {
        (*priority) = 0.0123 + (1e-12 * index) - (4e-6 * (!e->data[index].sub_month_label));
        (*must_display) = 0;
    }

    // Make list of possible label positions
    possible_positions[0] = (label_position){xp_a, yp_a, 0, 0, 0, h_align, v_align};
    possible_positions[1] = (label_position){xp_b, yp_b, 0, 0, 0, -h_align, -v_align};
    possible_positions[2] = (label_position){xp_c, yp_c, 0, 0, 0, h_align, v_align};
    possible_positions[3] = (label_position){xp_d, yp_d, 0, 0, 0, -h_align, -v_align};

    // If a line is drawn along the track, penalise positions on the far side of another part of the track
    const int track_drawn = (s->ephemeris_style == SW_EPHEMERIS_TRACK) ||
                            (s->ephemeris_style == SW_EPHEMERIS_SIDE_BY_SIDE_WITH_TRACK) ||
                            (s->ephemeris_style == SW_EPHEMERIS_SIDE_BY_SIDE_WITH_ARROW);
    if (track_drawn) {
        for (int j = 0; j < 4; j++) {
            if (ephemeris_leader_crosses_track(s, e, index, x_track, y_track,
                                               possible_positions[j].x, possible_positions[j].y)) {
                possible_positions[j].penalty = EPHEMERIS_LABEL_CROSSING_PENALTY;
            }
        }
    }
}

//! ephemeris_direction_after_end - Work out the direction in which a solar system object travels after the end of its
//! ephemeris track. We use the first of the positions computed at doubling time intervals after the end of the track
//! which lies at least <min_distance> from the end of the track on the canvas. This means that arrow heads point in
//! the direction the object travels over the next arrow-head length, even if the track changes direction sharply in
//! its last few data points, or the object is close to a stationary point. Positions which cannot be projected (e.g.
//! below the horizon), or where the object has not moved, are skipped. If a position jumps more than a quarter of
//! the canvas width, the object has crossed the edge where the projection wraps around, so we stop searching. If no
//! position reaches <min_distance>, we use the latest usable position found before stopping.
//! \param [in] s - A <chart_config> structure defining the properties of the star chart to be drawn.
//! \param [in] e - The ephemeris track
//! \param [in] min_distance - The distance the object should travel before we measure its direction of travel; Cairo
//! pixels. Typically, this is the length of the arrow head.
//! \return - The direction of travel, as an angle in Cairo pixel coordinates (radians), or NaN if not known

static double ephemeris_direction_after_end(const chart_config *s, const ephemeris *e, const double min_distance) {
    if (e->point_count < 1) return GSL_NAN;
    const ephemeris_point *p_last = &e->data[e->point_count - 1];

    // Project the final point of the track into canvas coordinates
    double x_last, y_last, x_last_canvas, y_last_canvas;
    plane_project(&x_last, &y_last, s, p_last->ra, p_last->dec, epoch_j2000, 0);
    fetch_canvas_coordinates(&x_last_canvas, &y_last_canvas, x_last, y_last, s);

    // Loop over the positions after the end of the track, which are in order of increasing time. These may lie off
    // the edge of the canvas, as we only use them to determine the object's direction of travel.
    double direction = GSL_NAN;
    for (int j = 0; j < EPHEMERIS_POINTS_AFTER_END; j++) {
        const ephemeris_point *p = &e->points_after_end[j];

        // Project this position into canvas coordinates
        double x_after, y_after, x_after_canvas, y_after_canvas;
        plane_project(&x_after, &y_after, s, p->ra, p->dec, epoch_j2000, 0);
        fetch_canvas_coordinates(&x_after_canvas, &y_after_canvas, x_after, y_after, s);

        // Skip positions which could not be projected, or where the object has not moved
        const double dx = x_after_canvas - x_last_canvas;
        const double dy = y_after_canvas - y_last_canvas;
        const double distance = hypot(dx, dy);
        if ((!gsl_finite(distance)) || (distance <= 0)) continue;

        // If this position has jumped a large distance across the canvas, the object has crossed the edge where the
        // projection wraps around (e.g. RA 0h / 24h on a 360-degree chart). This position, and all later ones, give a
        // misleading direction, so keep the direction from the previous position.
        if (distance > 0.25 * s->width * s->cm) break;

        // Use this position, unless a later one is further than <min_distance> from the end of the track
        direction = atan2(dy, dx);
        if (distance >= min_distance) break;
    }

    return direction;
}

//! plot_ephemeris - Plot an ephemeris for a solar system object.
//! \param [in] s - A <chart_config> structure defining the properties of the star chart to be drawn.
//! \param [in|out] ld - A <line_drawer> structure used to draw lines on a cairo surface.
//! \param [in|out] page - A <cairo_page> structure defining the cairo drawing context.
//! \param [in] trace_num - The number of the ephemeris to draw (an index within <s->ephemeris_definitions>).

void plot_ephemeris(chart_config *s, line_drawer *ld, cairo_page *page, const int trace_num) {
    // Pointer to ephemeris data
    const ephemeris *e = &s->ephemeris_data[trace_num];

    // Work out what colour to use
    const int ephemeris_colour_index = trace_num % s->ephemeris_col_final_count;
    const colour colour_final = s->ephemeris_col[ephemeris_colour_index];
    const int ephemeris_label_index = trace_num % s->ephemeris_label_col_final_count;
    const colour colour_label_final = s->ephemeris_label_col[ephemeris_label_index];

    // Test if we are plotting the Moon
    const int is_moon = ((str_cmp_no_case(e->obj_id, "P301") == 0) ||
                         (str_cmp_no_case(e->obj_id, "moon") == 0));

    // Test if we are plotting the Sun
    const int is_sun = (str_cmp_no_case(e->obj_id, "sun") == 0);

    // Arrays to hold the pixel coordinates of each ephemeris point
    double *x = (double *) malloc(e->point_count * sizeof(double)); // tangent plane coordinates; radians
    double *y = (double *) malloc(e->point_count * sizeof(double)); // tangent plane coordinates; radians
    double *theta = (double *) malloc(e->point_count * sizeof(double)); // position angle; radians

    if ((x == NULL) || (y == NULL) || (theta == NULL)) {
        stch_fatal(__FILE__, __LINE__, "Malloc fail.");
        exit(1);
    }

    // Loop over the points in the ephemeris, and project them into pixel coordinates
    for (int i = 0; i < e->point_count; i++) {
        // Work out the coordinates of each ephemeris data point on the plotting canvas
        plane_project(&x[i], &y[i], s, e->data[i].ra, e->data[i].dec, epoch_j2000, 0);
    }

    // Work out the direction of travel at each point along the path
    for (int i = 0; i < e->point_count; i++) {
        int j;
        if (i < 1) {
            j = i + 1;
        } else if (i >= e->point_count - 1) {
            j = i - 1;
        } else if ((!isfinite(x[i - 1])) || (!isfinite(y[i - 1]))) {
            j = i + 1;
        } else {
            j = i - 1;
        }
        if ((j < 0) || (j >= e->point_count) ||
            (!isfinite(x[i])) || (!isfinite(y[i])) || (!isfinite(x[j])) || (!isfinite(y[j]))) {
            theta[i] = GSL_NAN;
        } else {
            // Sort two data points into order
            int p0, p1;
            if (j > i) {
                p0 = i;
                p1 = j;
            } else {
                p0 = j;
                p1 = i;
            }

            // Work out direction of travel
            theta[i] = atan2(y[p1] - y[p0], x[p1] - x[p0]);
        }
    }

    // Draw ephemeris line, if needed
    if ((s->ephemeris_style == SW_EPHEMERIS_TRACK) || (s->ephemeris_style == SW_EPHEMERIS_SIDE_BY_SIDE_WITH_TRACK)) {
        // Set line width
        const double line_width = 2;
        cairo_set_line_width(s->cairo_draw, line_width * s->line_width_base);

        // Set line colour
        ld_pen_up(ld, GSL_NAN, GSL_NAN, NULL, 1);
        cairo_set_source_rgba(s->cairo_draw,
                              colour_final.red, colour_final.grn, colour_final.blu, colour_final.alpha);
        ld_label(ld, NULL, 1, 1);

        // Loop over the points in the ephemeris, and draw a line across the star chart
        for (int i = 0; i < e->point_count; i++) {
            // Add this point to the line we are tracing. This includes points which lie off the edge of the star chart,
            // so that the line extends to the edge, and is broken if the object leaves the chart and later returns
            ld_point(ld, x[i], y[i], NULL);
        }

        // We have finished tracing ephemeris line, so lift the pen
        ld_pen_up(ld, GSL_NAN, GSL_NAN, NULL, 1);
    }

    // Draw tick marks to indicate notable points along the path of the object
    if (s->ephemeris_style == SW_EPHEMERIS_TRACK) {
        int is_first_label = 1;

        for (int i = 0; i < e->point_count; i++) {
            // Work out how long this tick mark should be; major time points get longer ticks
            const double tick_len_cm = e->data[i].sub_month_label ? 0.12 : 0.2; // cm
            const double line_width = e->data[i].sub_month_label ? 0.8 : 2;
            const double tick_len_radians = tick_len_cm * s->wlin / s->width; // radians

            cairo_set_line_width(s->cairo_draw, line_width * s->line_width_base);

            // Work out direction of ephemeris track
            // This can be NaN when ephemeris track is the same twice running; deal gracefully with it
            const double theta_this = gsl_finite(theta[i]) ? theta[i] : 0.0;

            // Ignore points which are off the side of the star chart, or which could not be projected
            if ((!gsl_finite(x[i])) || (!gsl_finite(y[i])) ||
                (x[i] < s->x_min) || (x[i] > s->x_max) || (y[i] < s->y_min) || (y[i] > s->y_max)) {
                continue;
            }

            // Add point to label exclusion region so that labels don't collide with it
            chart_add_label_exclusion(page, s,
                                      x[i] - tick_len_radians * 0.1, x[i] + tick_len_radians * 0.1,
                                      y[i] - tick_len_radians * 0.1, y[i] + tick_len_radians * 0.1);

            // Make tick mark
            if (e->data[i].text_label != NULL) {
                const double theta_deg = theta_this * 180 / M_PI;

                // Add tick mark to label exclusion region so that labels don't collide with it
                chart_add_label_exclusion(page, s,
                                          x[i] - tick_len_radians * 0.4, x[i] + tick_len_radians * 0.4,
                                          y[i] - tick_len_radians * 0.4, y[i] + tick_len_radians * 0.4);

                // Draw tick mark
                ld_pen_up(ld, GSL_NAN, GSL_NAN, NULL, 1);
                ld_label(ld, NULL, 1, 1);
                ld_point(ld, x[i] + tick_len_radians * sin(theta_this),
                         y[i] - tick_len_radians * cos(theta_this), NULL);
                ld_point(ld, x[i] - tick_len_radians * sin(theta_this),
                         y[i] + tick_len_radians * cos(theta_this), NULL);
                ld_pen_up(ld, GSL_NAN, GSL_NAN, NULL, 1);

                // Work out possible positions for labelling this tick mark
                double priority;
                int must_display;
                label_position possible_positions[4];
                ephemeris_label_possible_positions(s, e, i, x, y, theta_deg, is_first_label,
                                                   tick_len_radians, &priority, &must_display, possible_positions);

                // Write text label
                const double font_size = e->data[i].sub_month_label ? 1.6 : 1.8;
                const double extra_margin = e->data[i].sub_month_label ? 2 : 0;
                chart_label_buffer(page, s, colour_label_final, e->data[i].text_label,
                                   possible_positions, 4,
                                   0, 1, font_size, 1, 0,
                                   extra_margin, priority, must_display, 1);

                // We have now rendered first label
                is_first_label = 0;
            }
        }
    }

    // Overlay an arrow, if requested
    if (s->ephemeris_style == SW_EPHEMERIS_SIDE_BY_SIDE_WITH_ARROW) {
        const double line_width = 3.8 * s->ephemeris_arrow_line_width;

        // Work out what colour to use for the arrow
        const int ephemeris_arrow_colour_index = trace_num % s->ephemeris_arrow_col_final_count;
        const colour arrow_colour_final = s->ephemeris_arrow_col[ephemeris_arrow_colour_index];

        if (!s->ephemeris_show_arrow_shadow) {
            // Set drawing style for the arrow
            ld_pen_up(ld, GSL_NAN, GSL_NAN, NULL, 1);
            cairo_set_line_width(s->cairo_draw, line_width * s->line_width_base);
            cairo_set_source_rgba(s->cairo_draw,
                                  arrow_colour_final.red, arrow_colour_final.grn, arrow_colour_final.blu,
                                  arrow_colour_final.alpha);
            ld_label(ld, NULL, 1, 1);

            // Loop over the points in the ephemeris, and draw a line across the star chart
            for (int i = 0; i < e->point_count; i++) {
                // Add this point to the line we are tracing. This includes points which lie off the edge of the star
                // chart, so that the line extends to the edge, and is broken if the object leaves the chart and returns
                ld_point(ld, x[i], y[i], NULL);
            }

            // We have finished tracing ephemeris line, so lift the pen
            ld_pen_up(ld, GSL_NAN, GSL_NAN, NULL, 1);

            // Draw final arrow head
            if (e->point_count > 2) {
                const int i1 = e->point_count - 1;

                // Check that the final ephemeris data point is within the bounds of the plotting canvas
                const int abort = ((x[i1] < s->x_min) || (x[i1] > s->x_max) ||
                                   (y[i1] < s->y_min) || (y[i1] > s->y_max));

                // Work out the object's future direction of travel, over the next arrow-head length
                const double stalk_length = CONST_ARROW_HEADSIZE * line_width * s->line_width_base;
                const double direction = ephemeris_direction_after_end(s, e, stalk_length);

                if ((!abort) && gsl_finite(direction)) {
                    // Convert to canvas coordinates
                    double x1_canvas, y1_canvas;
                    fetch_canvas_coordinates(&x1_canvas, &y1_canvas, x[i1], y[i1], s);

                    // Place the start of the arrow one arrow-head length behind the end of the track, along the
                    // future direction of travel, so that the arrow head points the way the object is moving
                    const double x0_canvas = x1_canvas - stalk_length * cos(direction);
                    const double y0_canvas = y1_canvas - stalk_length * sin(direction);

                    // Draw arrow
                    draw_arrow(s, line_width, 0, 1,
                               x0_canvas, y0_canvas, x1_canvas, y1_canvas);
                }
            }
        } else {
            // Work out the object's future direction of travel, over the next arrow-head length
            const double thick_line_width = line_width * 0.45;
            const double head_length = CONST_ARROW_HEADSIZE_THICK * thick_line_width * s->line_width_base;
            const double direction = ephemeris_direction_after_end(s, e, head_length);

            // Construct path for the arrow
            draw_thick_arrow(s, thick_line_width, 0, 1, x, y, theta, e->point_count, direction);

            // Fill arrow
            cairo_set_source_rgba(s->cairo_draw,
                                  arrow_colour_final.red, arrow_colour_final.grn, arrow_colour_final.blu,
                                  arrow_colour_final.alpha);
            cairo_fill_preserve(s->cairo_draw);

            // Stroke outline of the arrow
            cairo_set_line_width(s->cairo_draw, 0.6 * s->line_width_base);
            cairo_set_source_rgb(s->cairo_draw, 0, 0, 0);
            cairo_stroke(s->cairo_draw);
        }
    }

    // Draw multiple object images side-by-side, if needed
    if (
        (s->ephemeris_style == SW_EPHEMERIS_SIDE_BY_SIDE) ||
        (s->ephemeris_style == SW_EPHEMERIS_SIDE_BY_SIDE_WITH_TRACK) ||
        (s->ephemeris_style == SW_EPHEMERIS_SIDE_BY_SIDE_WITH_ARROW)
    ) {
        int is_first_label = 1;

        // Loop over the points in the ephemeris, and draw a line across the star chart
        for (int i = 0; i < e->point_count; i++) {
            // Check that ephemeris data point is within the bounds of the plotting canvas
            if ((x[i] < s->x_min) || (x[i] > s->x_max) || (y[i] < s->y_min) || (y[i] > s->y_max)) continue;

            // Work out direction of ephemeris track
            // This can be NaN when ephemeris track is the same twice running; deal gracefully with it
            const double theta_this = gsl_finite(theta[i]) ? theta[i] : 0.0;
            const double theta_deg = theta_this * 180 / M_PI;

            // Only draw a planet representations for data points with associated text labels
            if (e->data[i].text_label != NULL) {
                // Draw object
                if (is_moon && s->solar_system_show_moon_phase) {
                    // Show Moon with representation of phase
                    draw_moon(s, page, colour_label_final, x[i], y[i],
                              e->data[i].ra, e->data[i].dec, e->data[i].angular_size,
                              e->data[i].jd, e->data[i].text_label, 0);
                } else if (is_sun && s->solar_system_sun_actual_size) {
                    // Show Sun at actual scale
                    draw_sun(s, page, colour_label_final, x[i], y[i], e->data[i].angular_size,
                             e->data[i].text_label, 0);
                } else {
                    // If object is fainter than mag limit, then ensure the splodge we draw is not too small
                    const double mag_size = gsl_min(e->data[i].mag, s->ephemeris_minimum_size);

                    // Calculate the radius of this object on tha canvas, following the same magnitude scheme as for
                    // stars
                    const double mag_reference = (mag_size < s->mag_max) ? (s->mag_max) : mag_size;
                    const double size_inches = get_star_size(s, mag_reference);

                    // Calculate the radius of this object on tha canvas
                    const double obj_size_pixels = size_inches * s->dpi;
                    const double obj_size_radians = obj_size_pixels / (s->width * s->cm) * (s->x_max - s->x_min);

                    // Work out possible positions for labelling this tick mark
                    double priority;
                    int must_display;
                    const int possible_positions_count = 4;
                    label_position possible_positions[4];
                    ephemeris_label_possible_positions(s, e, i, x, y, theta_deg, is_first_label,
                                                       obj_size_radians * 1.4,
                                                       &priority, &must_display, possible_positions);

                    // Check whether this is a comet
                    const int is_comet = e->is_comet;
                    const double sun_pa = e->data[i].sun_pa;

                    // Draw a circular splodge on the star chart
                    draw_solar_system_object(s, page, colour_final, colour_label_final,
                                             mag_size, x[i], y[i], is_comet, sun_pa,
                                             e->data[i].text_label, &priority, must_display, 0, 1, 0,
                                             &possible_positions_count, possible_positions);
                }

                // We have now rendered first label
                is_first_label = 0;
            }
        }
    }

    // Free the arrays we malloced
    if (x != NULL) free(x);
    if (y != NULL) free(y);
    if (theta != NULL) free(theta);
}

//! draw_ephemeris_table - Draw a table of the brightness of the object whose ephemeris we have drawn
//! \param [in] s - A <chart_config> structure defining the properties of the star chart to be drawn.
//! \param [in] legend_y_pos - The vertical pixel position of the top of the next legend to go under the star chart.
//! \param [in] draw_output - Boolean indicating whether we draw output, or simply measure the output
//! \param [out] width_out - Output the width of the legend we produced

double draw_ephemeris_table(const chart_config *s, double legend_y_pos, const int draw_output, double *width_out) {
    char text_buffer[FNAME_LENGTH];

    // If requested, output the width of the table we produced
    if (width_out != NULL) *width_out = 0;

    // Loop over objects in turn
    for (int i = 0; i < s->ephemeris_final_count; i++) {
        // Pointer to ephemeris data
        const ephemeris *e = &s->ephemeris_data[i];

        // Duration of ephemeris, days
        const double ephemeris_duration = s->ephemeris_data[i].jd_end - s->ephemeris_data[i].jd_start;

        // Column widths (in cm) -- Date, Magnitude, Phase, Angular size
        double col_widths[] = {3.5, 1.5, 1.5, 2.5, 0, 0};

        // Hide phase column if object always shows full phase
        if (e->minimum_phase > 0.96) col_widths[2] = 0;

        // Decide whether to express angular size in arcseconds or arcminutes
        char angular_size_unit = '"';
        if (e->maximum_angular_size > 120) angular_size_unit = '\'';
        if (e->maximum_angular_size < 1) col_widths[3] = 0;

        // Work out physical dimensions of table
        // The text offset
        const double margin_h = 0.15;
        const double margin_v = 0.1;

        // The width of the table
        const double w_item = col_widths[0] + col_widths[1] + col_widths[2] + col_widths[3];

        if (width_out != NULL) *width_out = gsl_max(*width_out, w_item);

        // The horizontal position of the left edge of the legend
        const double x0 = s->canvas_offset_x + s->width - w_item;

        // The horizontal position of the right edge of the legend
        const double x2 = s->canvas_offset_x + s->width;

        // The top edge of the legend
        const double y0 = legend_y_pos;

        // Reset font and line width
        const double font_size = 3.6 * s->mm * s->font_size / s->cm; // cm
        const double line_height = font_size * 1.3;
        legend_y_pos += line_height;
        double y = legend_y_pos - margin_v;

        if (draw_output) {
            cairo_select_font_face(s->cairo_draw, s->font_family, CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
            cairo_set_font_size(s->cairo_draw, font_size * s->cm);
            cairo_set_line_width(s->cairo_draw, 2 * s->line_width_base);
            cairo_set_source_rgb(s->cairo_draw, 0, 0, 0);

            cairo_move_to(s->cairo_draw, x0 * s->cm, (legend_y_pos - line_height) * s->cm);
            cairo_line_to(s->cairo_draw, x2 * s->cm, (legend_y_pos - line_height) * s->cm);
            cairo_move_to(s->cairo_draw, x0 * s->cm, legend_y_pos * s->cm);
            cairo_line_to(s->cairo_draw, x2 * s->cm, legend_y_pos * s->cm);
            cairo_stroke(s->cairo_draw);

            // Write column headings
            double x = x0 + margin_h;

            // Date column
            if (col_widths[0] > 0) {
                cairo_move_to(s->cairo_draw, x * s->cm, y * s->cm);
                cairo_show_text(s->cairo_draw, "Date");
                x += col_widths[0];
            }

            // Magnitude column
            if (col_widths[1] > 0) {
                cairo_move_to(s->cairo_draw, x * s->cm, y * s->cm);
                cairo_show_text(s->cairo_draw, "Mag");
                x += col_widths[1];
            }

            // Phase column
            if (col_widths[2] > 0) {
                cairo_move_to(s->cairo_draw, x * s->cm, y * s->cm);
                cairo_show_text(s->cairo_draw, "Phase");
                x += col_widths[2];
            }

            // Angular size column
            if (col_widths[3] > 0) {
                cairo_move_to(s->cairo_draw, x * s->cm, y * s->cm);
                cairo_show_text(s->cairo_draw, "Angular size");
                x += col_widths[3];
            }
        }

        // Advance vertically below column headings
        y += line_height;
        legend_y_pos += line_height;

        // Keep track of which day we last saw
        int previous_day_of_month = -1;

        // Loop over ephemeris data points
        double latest_mag_displayed = e->data[0].mag;
        for (int j = 0; j < e->point_count; j++) {
            // Extract calendar date components for this ephemeris data point
            int year, month, day, hour, minute, status = 0;
            double second;
            inv_julian_day(e->data[j].jd,
                           &year, &month, &day, &hour, &minute, &second,
                           &status, temp_err_string);

            // Abort on error
            if (status) {
                stch_error(temp_err_string);
                continue;
            }

            // Reject this point if it is within same day as previous point
            if (day == previous_day_of_month) continue;
            previous_day_of_month = day;

            // Decide whether to include this point in our table
            // Force an update to the table if the brightness of the object has changed considerably
            int force_display = 0;
            if ((fabs(e->data[j].mag - latest_mag_displayed) > 1) &&
                ((day == 1) || (day == 7) || (day == 15) || (day == 21))) {
                force_display = 1;
                latest_mag_displayed = e->data[j].mag;
            }

            if (!force_display) {
                if (ephemeris_duration > 10 * 365) {
                    if ((day != 1) || (month != 1) || (year % 2)) continue;
                } else if (ephemeris_duration > 5 * 365) {
                    if ((day != 1) || (month != 1)) continue;
                } else if (ephemeris_duration > 2 * 365) {
                    if ((day != 1) || (((month - 1) % 6) != 0)) continue;
                } else if (ephemeris_duration > 365) {
                    if ((day != 1) || (((month - 1) % 3) != 0)) continue;
                } else if (ephemeris_duration > 170) {
                    if ((day != 1) || (((month - 1) % 2) != 0)) continue;
                } else if (ephemeris_duration > 100) {
                    if (day != 1) continue;
                } else if (ephemeris_duration > 60) {
                    if ((day != 1) && (day != 15)) continue;
                } else if (ephemeris_duration > 21) {
                    if ((day != 1) && (day != 7) && (day != 15) && (day != 21)) continue;
                } else if (ephemeris_duration > 14) {
                    if (((day - 1) % 4) != 0) continue;
                } else if (ephemeris_duration > 7) {
                    if (((day - 1) % 2) != 0) continue;
                }
            }

            // Make an entry in the table for this day
            double x = x0 + margin_h;
            if (draw_output) {
                cairo_select_font_face(s->cairo_draw, s->font_family, CAIRO_FONT_SLANT_NORMAL,
                                       CAIRO_FONT_WEIGHT_NORMAL);

                // Extract calendar date components for this ephemeris data point
                if (col_widths[0] > 0) {
                    sprintf(text_buffer, "%d %.3s %d", year, get_month_name(month), day);
                    cairo_move_to(s->cairo_draw, x * s->cm, y * s->cm);
                    cairo_show_text(s->cairo_draw, text_buffer);
                    x += col_widths[0];
                }

                // Magnitude column
                if (col_widths[1] > 0) {
                    sprintf(text_buffer, "%.1f", e->data[j].mag);
                    cairo_move_to(s->cairo_draw, x * s->cm, y * s->cm);
                    cairo_show_text(s->cairo_draw, text_buffer);
                    x += col_widths[1];
                }

                // Phase column
                if (col_widths[2] > 0) {
                    sprintf(text_buffer, "%.0f%%", e->data[j].phase * 100);
                    cairo_move_to(s->cairo_draw, x * s->cm, y * s->cm);
                    cairo_show_text(s->cairo_draw, text_buffer);
                    x += col_widths[2];
                }

                // Angular size column
                if (col_widths[3] > 0) {
                    sprintf(text_buffer, "%.1f%c", e->data[j].angular_size / (angular_size_unit == '"' ? 1 : 60),
                            angular_size_unit);
                    cairo_move_to(s->cairo_draw, x * s->cm, y * s->cm);
                    cairo_show_text(s->cairo_draw, text_buffer);
                    x += col_widths[3];
                }
            }

            // Move down to next row
            y += line_height;
            legend_y_pos += line_height;
        }

        if (draw_output) {
            const double y1 = legend_y_pos - line_height;
            // Draw bottom table horizontal
            cairo_move_to(s->cairo_draw, x0 * s->cm, y1 * s->cm);
            cairo_line_to(s->cairo_draw, x2 * s->cm, y1 * s->cm);

            // Draw table verticals
            double x = x0;
            for (int k = 0; k <= 4; k++) {
                cairo_move_to(s->cairo_draw, x * s->cm, y0 * s->cm);
                cairo_line_to(s->cairo_draw, x * s->cm, y1 * s->cm);
                x += col_widths[k];
            }

            // Stroke all lines
            cairo_stroke(s->cairo_draw);
        }

        // Bottom margin
        legend_y_pos += 0.4;
    }

    return legend_y_pos;
}
