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
#include <math.h>
#include <unistd.h>
#include <sys/stat.h>

#include <gsl/gsl_math.h>

#include "astroGraphics/starListReader.h"
#include "coreUtils/asciiDouble.h"
#include "coreUtils/binaryCache.h"
#include "coreUtils/errorReport.h"
#include "mathsTools/precession.h"
#include "mathsTools/projection.h"
#include "mathsTools/sphericalTrig.h"
#include "settings/chart_config.h"

// Length of buffer used for manipulating object names
#define BUFLEN 1020

// Binary file format version number
const int binary_format_version = 5;

// Conversion factor from milliarcseconds to radians
#define MAS_TO_RADIANS (M_PI / 180. / 3600. / 1000.)

// Length of a Julian year, in days
#define JULIAN_YEAR 365.25

// Filenames
const char *ascii_star_catalogue = SRCDIR "../data_generated/star_catalogue_merged/star_charter_stars.dat.gz";
const char *binary_star_catalogue = SRCDIR "../data_generated/star_catalogue_merged/star_charter_stars.bin";

// Define tiling pattern
tiling_level_definition object_tilings[] = {{6.5,  1,  1},
                                            {8.5,  5,  10},
                                            {10.2, 10, 20},
                                            {12,   20, 40},
                                            {13,   40, 80},
                                            {14,   80, 160},
                                            {-1,   -1, -1}
};


//! open_binary_star_catalogue_if_current - Open the binary catalogue listing all the stars, but only if it exists,
//! has the correct format version, and is newer than the ASCII catalogue it was generated from.
//! \return - File handle, or NULL if the binary catalogue needs regenerating
static FILE *open_binary_star_catalogue_if_current() {
    // Open the binary catalogue listing all the stars
    FILE *file = fopen(binary_star_catalogue, "r");

    // If binary file was opened, check the version number is correct
    if (file != NULL) {
        int version_number = -1;
        if ((fread(&version_number, sizeof(int), 1, file) != 1) || (version_number != binary_format_version)) {
            fclose(file);
            file = NULL;
        }
    }

    // If the ASCII catalogue has been regenerated since the binary file was made, the binary file is stale
    if (file != NULL) {
        struct stat ascii_stat, binary_stat;
        if ((stat(ascii_star_catalogue, &ascii_stat) == 0) && (stat(binary_star_catalogue, &binary_stat) == 0) &&
            (ascii_stat.st_mtime > binary_stat.st_mtime)) {
            fclose(file);
            file = NULL;
        }
    }

    return file;
}

//! open_binary_star_catalogue - Open the binary catalogue listing all the stars (for reading). If it is missing or
//! stale, regenerate it from the ASCII catalogue. Only one process may regenerate it at a time: any other process
//! which finds the binary catalogue unusable while a regeneration is in progress exits immediately with an error,
//! rather than starting a second (slow, memory-hungry) regeneration of its own.
//! \return - File handle
FILE *open_binary_star_catalogue() {
    FILE *file = open_binary_star_catalogue_if_current();

    // If binary file did not open successfully, recreate it from the ASCII catalogue
    if (file == NULL) {
        // Take a lock, so that only one process regenerates the catalogue at once. If another process is already
        // doing so, or this process cannot write the catalogue, this exits immediately with a fatal error.
        const int lock_fd = binary_cache_lock(binary_star_catalogue);

        // Another process may have finished regenerating the catalogue between our check and taking the lock
        file = open_binary_star_catalogue_if_current();

        if (file == NULL) {
            star_list_to_binary();
            file = open_binary_star_catalogue_if_current();
        }

        // Release lock
        binary_cache_unlock(lock_fd);

        if (file == NULL) stch_fatal(__FILE__, __LINE__, "Could not open binary star catalogue for reading");
    }

    // Return to the beginning of the file
    fseek(file, 0, SEEK_SET);
    return file;
}

//! read_binary_star_catalogue_headers - Read the data contained in the header of the binary star catalogue
//! \param [in] file - File handle to read the header from
//! \return - A <tiling_information> structure
tiling_information read_binary_star_catalogue_headers(FILE *file) {
    // Read from the beginning of the file
    fseek(file, 0, SEEK_SET);

    // Read the header information from the binary catalogue
    tiling_information tiles;
    fread(&tiles.binary_version, sizeof(int), 1, file);
    fread(&tiles.file_stars_start_position, sizeof(unsigned long int), 1, file);
    fread(&tiles.total_level_count, sizeof(int), 1, file);
    fread(&tiles.total_tile_count, sizeof(int), 1, file);

    // Allocate storage for data structures
    tiles.tile_level_start_index = malloc(tiles.total_level_count * sizeof(int));
    tiles.tile_info = malloc(tiles.total_tile_count * sizeof(star_tile_info));

    // Read data structure describing where to find individual tiles in this data file
    fread(tiles.tile_level_start_index, tiles.total_level_count * sizeof(int), 1, file);
    fread(tiles.tile_info, tiles.total_tile_count * sizeof(star_tile_info), 1, file);
    return tiles;
}

//! write_binary_star_catalogue_headers - Write the data contained in the header of the binary star catalogue
//! \param [in] tiles - A <tiling_information> structure to write out
//! \param [in] out - File handle to write the headers to
void write_binary_star_catalogue_headers(const tiling_information *tiles, FILE *out) {
    // Write to the beginning of the file
    fseek(out, 0, SEEK_SET);

    // Write header information to binary file
    fwrite(&tiles->binary_version, sizeof(int), 1, out);
    fwrite(&tiles->file_stars_start_position, sizeof(unsigned long int), 1, out);
    fwrite(&tiles->total_level_count, sizeof(int), 1, out);
    fwrite(&tiles->total_tile_count, sizeof(int), 1, out);
    fwrite(tiles->tile_level_start_index, tiles->total_level_count * sizeof(int), 1, out);
    fwrite(tiles->tile_info, tiles->total_tile_count * sizeof(star_tile_info), 1, out);
}

//! Free up the storage used by a <tiling_information> structure
//! \param [in|out] tiles - A <tiling_information> structure to free
void free_binary_star_catalogue_headers(tiling_information *tiles) {
    if (tiles->tile_level_start_index != NULL) {
        free(tiles->tile_level_start_index);
        tiles->tile_level_start_index = NULL;
    }
    if (tiles->tile_info != NULL) {
        free(tiles->tile_info);
        tiles->tile_info = NULL;
    }
}

//! find_field_of_view_circle - Find a circle on the sky, centred on the middle of a star chart, which is large enough to
//! enclose everything that the chart shows. This is used to work out which tiles of the star catalogue we need to read.
//! \param [in] s - The chart we are determining field of view for
//! \return - The circle which encloses the chart's field of view
field_of_view_circle find_field_of_view_circle(const chart_config *s) {
    // If anything goes wrong below, then we enclose the whole sky
    const field_of_view_circle whole_sky = {0, 0, M_PI};

    // Find the point on the sky at the centre of the chart, in J2000.0 coordinates
    field_of_view_circle output = {0, 0, 0};
    inv_plane_project(&output.ra, &output.dec, epoch_j2000, s, (s->x_min + s->x_max) / 2, (s->y_min + s->y_max) / 2);
    if ((!gsl_finite(output.ra)) || (!gsl_finite(output.dec))) return whole_sky;

    // Walk around the edge of the chart, and find the point which is furthest from the centre
    const int steps_per_side = 64;
    const double corners[5][2] = {
        {s->x_min, s->y_min}, {s->x_max, s->y_min}, {s->x_max, s->y_max}, {s->x_min, s->y_max}, {s->x_min, s->y_min}
    };
    double ra_previous = 0, dec_previous = 0, longest_step = 0;

    for (int side = 0; side < 4; side++)
        for (int step = 0; step <= steps_per_side; step++) {
            const double fraction = step / (double) steps_per_side;
            const double x = corners[side][0] * (1 - fraction) + corners[side + 1][0] * fraction;
            const double y = corners[side][1] * (1 - fraction) + corners[side + 1][1] * fraction;

            // If any part of the edge of the chart lies off the edge of the sky, then the chart may show a whole hemisphere
            double ra, dec;
            inv_plane_project(&ra, &dec, epoch_j2000, s, x, y);
            if ((!gsl_finite(ra)) || (!gsl_finite(dec))) return whole_sky;

            output.radius = gsl_max(output.radius, angDist_RADec(output.ra, output.dec, ra, dec));

            // Keep track of the greatest distance between neighbouring points on the edge of the chart
            if ((side > 0) || (step > 0)) {
                longest_step = gsl_max(longest_step, angDist_RADec(ra_previous, dec_previous, ra, dec));
            }
            ra_previous = ra;
            dec_previous = dec;
        }

    // The edge of the chart may bulge outwards between the points we have sampled
    output.radius += longest_step / 2;

    // Stars are filed in tiles according to their positions in J2000.0, but may have moved by the epoch of the chart
    const double fastest_proper_motion = 10.5 / 3600 * M_PI / 180; // Radians per year; Barnard's Star
    output.radius += fastest_proper_motion * fabs(s->julian_date_tt - epoch_j2000) / JULIAN_YEAR;

    // If the chart shows more than a hemisphere, its edge doesn't tell us how much of the sky lies within it
    if (!(output.radius < M_PI / 2)) return whole_sky;
    return output;
}

//! test_if_tile_in_field_of_view - Test if a particular tile may be visible within the field of view of a chart. This
//! errs on the side of including tiles which lie just outside the chart, but never rejects a tile which is visible.
//! \param [in] fov - The circle which encloses the chart's field of view, from <find_field_of_view_circle>
//! \param [in] level - Tiling level index
//! \param [in] ra_index - The RA tile index within tiling level <level>
//! \param [in] dec_index - The Dec tile index within tiling level <level>
//! \return - Boolean flag indicating whether we need to plot stars from within this tile
int test_if_tile_in_field_of_view(const field_of_view_circle *fov, const int level, const int ra_index,
                                  const int dec_index) {
    // Work out the sky area covered by this tile
    const double ra_min = ra_index * (2 * M_PI) / object_tilings[level].ra_bins;
    const double ra_max = ra_min + (2 * M_PI) / object_tilings[level].ra_bins;
    const double dec_min = (dec_index / (double) object_tilings[level].dec_bins - 0.5) * M_PI;
    const double dec_max = dec_min + M_PI / object_tilings[level].dec_bins;

    // If this tile covers more than a hemisphere, then always include it
    if (ra_max - ra_min >= M_PI) return 1;

    // Find the radius of a circle, centred on the middle of this tile, which encloses the whole tile. For tiles less than
    // a hemisphere across, the most distant point is always one of the corners.
    const double ra_mid = (ra_min + ra_max) / 2;
    const double dec_mid = (dec_min + dec_max) / 2;
    const double tile_radius = gsl_max(angDist_RADec(ra_mid, dec_mid, ra_min, dec_min),
                                       angDist_RADec(ra_mid, dec_mid, ra_min, dec_max));

    // This tile may be visible if the two circles overlap. Allow a small margin for rounding errors.
    const double separation = angDist_RADec(ra_mid, dec_mid, fov->ra, fov->dec);
    return separation <= fov->radius + tile_radius + 1e-6;
}

//! copy_name - Copy a string into a static character buffer where we can edit it.
//! \param [in] in - Input string
//! \return - Output copy of string
static char *copy_name(const char *in) {
    int i;
    static char buf[BUFLEN + 4];
    for (i = 0; ((i < BUFLEN) && ((in[i] < '\0') || (in[i] > ' '))); i++) buf[i] = in[i];
    buf[i] = '\0';
    return buf;
}

//! read_star_definition_from_ascii - Extract information about a star from a line of text
//! \param [in] line - The ASCII entry for the star
//! \return - A star_definition structure
static star_definition read_star_definition_from_ascii(const char *line) {
    const char *scan = line;
    star_definition sd;
    while ((*scan > '\0') && (*scan <= ' ')) scan++;
    if (scan[0] == '\0') {
        // Blank line; return null output
        sd.ra = GSL_NAN;
        return sd;
    }
    memset((void *) &sd, 0, sizeof(star_definition)); // Ensures md5 checksum is the same on each run
    sd.hd_num = (int) get_float(scan, NULL);
    scan = next_word(scan);
    sd.ybsn_num = (int) get_float(scan, NULL);
    scan = next_word(scan);
    sd.hip_num = (int) get_float(scan, NULL);
    scan = next_word(scan);
    sd.ra = get_float(scan, NULL) / 180. * M_PI;
    scan = next_word(scan);
    sd.dec = get_float(scan, NULL) / 180. * M_PI;
    scan = next_word(scan);
    sd.pm_ra = get_float(scan, NULL) * MAS_TO_RADIANS;
    scan = next_word(scan);
    sd.pm_dec = get_float(scan, NULL) * MAS_TO_RADIANS;
    scan = next_word(scan);
    sd.mag = get_float(scan, NULL);
    scan = next_word(scan);
    sd.mag_bv = get_float(scan, NULL);
    scan = next_word(scan);
    sd.parallax = get_float(scan, NULL);
    scan = next_word(scan);
    sd.distance = get_float(scan, NULL);
    scan = next_word(scan);
    snprintf(sd.name1, sizeof(sd.name1), "%s", copy_name(scan)); // Bayer letter
    scan = next_word(scan);
    snprintf(sd.name2, sizeof(sd.name2), "%s", copy_name(scan)); // Full Bayer designation
    scan = next_word(scan);
    snprintf(sd.name3, sizeof(sd.name3), "%s", copy_name(scan)); // Name of star
    scan = next_word(scan);
    snprintf(sd.name4, sizeof(sd.name4), "%s", copy_name(scan)); // Catalogue designation of star
    scan = next_word(scan);
    snprintf(sd.name5, sizeof(sd.name5), "%s", copy_name(scan)); // Flamsteed number
    scan = next_word(scan);

    // Range of angular resolutions (arcsec) at which to draw this star, if it is part of a multiple-star system, and
    // the magnitude of the outermost system it belongs to
    sd.resolve_min = 0;
    sd.resolve_max = 0;
    sd.resolve_mag = sd.mag;
    if (*scan != '\0') {
        sd.resolve_min = get_float(scan, NULL) / 3600. * M_PI / 180.;
        scan = next_word(scan);
    }
    if (*scan != '\0') {
        sd.resolve_max = get_float(scan, NULL) / 3600. * M_PI / 180.;
        scan = next_word(scan);
    }
    if (*scan != '\0') sd.resolve_mag = get_float(scan, NULL);

    return sd;
}

//! calculate_bin_number - Calculate which tile this star should be put into
//! \param [in] sd - The star_definition for this star
//! \param [in] tile_level_start_index - The starting position for the tiles within each level of the hierarchy
//! \return - Integer offset within <tile_info> array
static int calculate_bin_number(const star_definition sd, const int *tile_level_start_index) {
    for (int level = 0; object_tilings[level].ra_bins > 0; level++)
        if (sd.mag <= object_tilings[level].faintest_mag) {
            const int ra_bin = floor((sd.ra / (2 * M_PI)) * object_tilings[level].ra_bins);
            const int dec_bin = floor(((sd.dec / M_PI) + 0.5) * object_tilings[level].dec_bins);
            const int bin_index = dec_bin * object_tilings[level].ra_bins + ra_bin;
            return tile_level_start_index[level] + bin_index;
        }

    // Star was too faint to fit within any tiling level
    return -1;
}

//! star_list_to_binary - Take the text-based list of stars in <star_charter_stars.dat> and turn it into a binary dump
//! in <star_charter_stars.bin>. This means we can read it much faster next time.
void star_list_to_binary() {
    // Structure to hold information about the tiling hierarchy
    tiling_information tiles;
    tiles.binary_version = binary_format_version;
    tiles.file_stars_start_position = 0;
    tiles.total_level_count = 0;
    tiles.total_tile_count = 0;
    tiles.tile_level_start_index = malloc(64 * sizeof(int));

    // Count total number of tiles
    int highest_level_number = 0;
    for (int level = 0; object_tilings[level].ra_bins > 0; level++) {
        tiles.tile_level_start_index[level] = tiles.total_tile_count;
        tiles.total_tile_count += object_tilings[level].ra_bins * object_tilings[level].dec_bins;
        highest_level_number = level;
    }
    tiles.total_level_count = highest_level_number + 1;

    // Create structure for holding number of stars in each tile
    tiles.tile_info = malloc(tiles.total_tile_count * sizeof(star_tile_info));
    for (int i = 0; i < tiles.total_tile_count; i++) {
        tiles.tile_info[i].file_position = 0;
        tiles.tile_info[i].star_count = 0;
    }

    // Open the output file before doing anything slow, so that we fail fast if it is not writable. We write to a
    // temporary file, and rename it into place only once it is complete, so that no other process ever sees a
    // partially-written catalogue.
    char tmp_filename[FNAME_LENGTH];
    binary_cache_tmp_filename(binary_star_catalogue, tmp_filename, FNAME_LENGTH);
    FILE *out = fopen(tmp_filename, "wb");
    if (out == NULL) stch_fatal(__FILE__, __LINE__, "Could not open binary star catalogue for output");

    // Cycle through input data file and count how many stars fall into each bin
    char cmd[FNAME_LENGTH];
    sprintf(cmd, "zcat %s", ascii_star_catalogue);

    // Open pipe using zcat to read the ascii star catalogue
    {
        FILE *in = popen(cmd, "r");
        if (!in) {
            stch_fatal(__FILE__, __LINE__, "Could not open ASCII star catalogue");
        }

        // Loop over the lines of the text-based input star catalogue
        while ((!feof(in)) && (!ferror(in))) {
            char line[FNAME_LENGTH];
            file_readline(in, line, sizeof line);

            // Read star's information from ASCII text
            const star_definition sd = read_star_definition_from_ascii(line);
            if (!gsl_finite(sd.ra)) continue;

            // Work out which bin this star should go into
            int bin_number = calculate_bin_number(sd, tiles.tile_level_start_index);

            // Add this star to the tally
            if (bin_number >= 0) {
                tiles.tile_info[bin_number].star_count++;
            }
        }

        // Close input ASCII file
        pclose(in);
    }

    // Now work out the position within the file where each tile will get written
    int total_star_count = 0;
    for (int i = 0; i < tiles.total_tile_count; i++) {
        tiles.tile_info[i].file_position = total_star_count;
        total_star_count += tiles.tile_info[i].star_count;
    }

    // Write header information to binary file
    write_binary_star_catalogue_headers(&tiles, out);

    // Note position within the file where we start writing star descriptors
    tiles.file_stars_start_position = ftell(out);

    // Rewrite header information to binary file, now that start position is set
    write_binary_star_catalogue_headers(&tiles, out);

    // Keep track of how many stars we have written to each tile
    int *stars_written = malloc(tiles.total_tile_count * sizeof(int));
    for (int i = 0; i < tiles.total_tile_count; i++) stars_written[i] = 0;

    // Open pipe using zcat to read the ascii star catalogue
    {
        FILE *in = popen(cmd, "r");
        if (!in) {
            stch_fatal(__FILE__, __LINE__, "Could not open ASCII star catalogue");
        }

        // Loop over the lines of the text-based input star catalogue
        while ((!feof(in)) && (!ferror(in))) {
            char line[FNAME_LENGTH];
            file_readline(in, line, sizeof line);

            // Read star's information from ASCII text
            const star_definition sd = read_star_definition_from_ascii(line);
            if (!gsl_finite(sd.ra)) continue;

            // Work out which bin this star should go into
            int bin_number = calculate_bin_number(sd, tiles.tile_level_start_index);

            // Reject this star if no bin was found
            if (bin_number < 0) continue;

            // Work out where, in the file, this star belongs
            const unsigned int offset_within_file =
                    tiles.tile_info[bin_number].file_position + stars_written[bin_number];
            const unsigned long int file_position =
                    tiles.file_stars_start_position + offset_within_file * sizeof(star_definition);

            // Write to correct position in file
            fseek(out, (long) file_position, SEEK_SET);

            // Write this star into the binary output file
            fwrite(&sd, sizeof(star_definition), 1, out);

            // Keep track of stars written into each tile
            stars_written[bin_number]++;
        }

        // Close input ASCII file
        pclose(in);
    }

    // Close output binary data file, and atomically move it into place
    if ((fclose(out) != 0) || (binary_cache_commit(binary_star_catalogue) != 0)) {
        unlink(tmp_filename);
        stch_fatal(__FILE__, __LINE__, "Could not write binary star catalogue");
    }

    // Free up the temporary arrays we used
    free_binary_star_catalogue_headers(&tiles);
    free(stars_written);
}

//! proper_motion_propagate - Calculate the position of a star at a given epoch, taking account of its proper motion.
//! The star is moved along a great circle at a constant angular rate. Radial velocities are not available, so we
//! neglect perspective acceleration, which is only significant for a handful of nearby stars over millennia.
//! \param [in] ra - Right ascension of star at epoch J2000.0; radians; J2000.0 equinox
//! \param [in] dec - Declination of star at epoch J2000.0; radians; J2000.0 equinox
//! \param [in] pm_ra - Proper motion, mu_alpha * cos(delta); radians per Julian year
//! \param [in] pm_dec - Proper motion, mu_delta; radians per Julian year
//! \param [in] julian_date_tt - The epoch at which to calculate the star's position (Julian date; TT)
//! \param [out] ra_out - Right ascension of star at requested epoch; radians; J2000.0 equinox
//! \param [out] dec_out - Declination of star at requested epoch; radians; J2000.0 equinox
void proper_motion_propagate(const double ra, const double dec, const double pm_ra, const double pm_dec,
                             const double julian_date_tt, double *ra_out, double *dec_out) {
    // Total proper motion of this star (radians per Julian year)
    const double pm_total = hypot(pm_ra, pm_dec);

    // Angular distance this star moves between J2000.0 and the requested epoch
    const double years = (julian_date_tt - epoch_j2000) / JULIAN_YEAR;
    const double theta = pm_total * years;

    if ((!gsl_finite(theta)) || (theta == 0)) {
        *ra_out = ra;
        *dec_out = dec;
        return;
    }

    const double sin_ra = sin(ra), cos_ra = cos(ra);
    const double sin_dec = sin(dec), cos_dec = cos(dec);

    // Unit vector pointing to the star, and unit vectors in the direction of increasing RA and Dec
    const double p[3] = {cos_dec * cos_ra, cos_dec * sin_ra, sin_dec};
    const double e_ra[3] = {-sin_ra, cos_ra, 0};
    const double e_dec[3] = {-sin_dec * cos_ra, -sin_dec * sin_ra, cos_dec};

    // Rotate star along the great circle in the direction of its proper motion
    const double cos_theta = cos(theta), sin_theta = sin(theta);
    double q[3];
    for (int i = 0; i < 3; i++) {
        const double u = (pm_ra * e_ra[i] + pm_dec * e_dec[i]) / pm_total;
        q[i] = p[i] * cos_theta + u * sin_theta;
    }

    double ra_new = atan2(q[1], q[0]);
    if (ra_new < 0) ra_new += 2 * M_PI;
    *ra_out = ra_new;
    *dec_out = asin(gsl_max(-1, gsl_min(1, q[2])));
}

//! star_position_at_epoch - Calculate the position of a star at a given epoch, taking account of its proper motion.
//! \param [in] sd - The star_definition for this star, with a position at epoch J2000.0
//! \param [in] julian_date_tt - The epoch at which to calculate the star's position (Julian date; TT)
//! \param [out] ra_out - Right ascension of star at requested epoch; radians; J2000.0 equinox
//! \param [out] dec_out - Declination of star at requested epoch; radians; J2000.0 equinox
void star_position_at_epoch(const star_definition *sd, const double julian_date_tt,
                            double *ra_out, double *dec_out) {
    proper_motion_propagate(sd->ra, sd->dec, sd->pm_ra, sd->pm_dec, julian_date_tt, ra_out, dec_out);
}

//! read_star_from_binary_catalogue - Read the next star from the binary star catalogue, and move it to its position
//! at the epoch of the star chart, taking account of its proper motion.
//! \param [in] file - File handle for the binary star catalogue, positioned at the start of a star record
//! \param [in] s - The chart we are drawing; its field <julian_date_tt> sets the epoch of the stars' positions
//! \param [out] sd - The star_definition we have read, with <ra> and <dec> at the chart's epoch
//! \return - Zero on success; nonzero if the read failed
int read_star_from_binary_catalogue(FILE *file, const chart_config *s, star_definition *sd) {
    if (fread(sd, sizeof(star_definition), 1, file) != 1) return 1;
    star_position_at_epoch(sd, s->julian_date_tt, &sd->ra, &sd->dec);
    return 0;
}

