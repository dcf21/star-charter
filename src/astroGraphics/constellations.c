// constellations.c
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

#include "astroGraphics/starListReader.h"
#include "coreUtils/asciiDouble.h"
#include "coreUtils/errorReport.h"
#include "mathsTools/projection.h"
#include "settings/chart_config.h"
#include "vectorGraphics/lineDraw.h"
#include "vectorGraphics/cairo_page.h"
#include "vectorGraphics/label_arranger.h"

#define BUFLEN 1020

//! replace_at_with_space - Copy the input string into a static buffer. Search the input string for @ characters, and
//! replace these with spaces. Useful as constellations are stored in text file with white-space separated columns, so
//! spaces in constellation names are encoded as @ signs.
//! \param [in] in - The input string
//! \return - Pointer to a static character buffer with the processed copy of the string.

static char *replace_at_with_space(const char *in) {
    int i, j;
    static char buf[BUFLEN + 4];
    char x;
    for (i = 0, j = 0; ((j < BUFLEN) && ((in[i] < '\0') || (in[i] > ' '))); i++, j++) {
        buf[j] = ((x = in[i]) == '@') ? ' ' : x;
    }
    buf[j] = '\0';
    return buf;
}

//! string_capitalise - Replace lowercase letters with uppercase equivalents
//! \param [in] in - The input string
//! \return - Pointer to a static character buffer with the processed copy of the string.
static char *string_capitalise(const unsigned char *in) {
    int i, j;
    static unsigned char buf[BUFLEN + 4];
    for (i = 0, j = 0; ((j < BUFLEN) && ((in[i] < '\0') || (in[i] >= ' '))); i++, j++) {
        if ((in[i] >= 'a') && (in[i] <= 'z')) {
            buf[j] = (char) (in[i] + 'A' - 'a');
        } else if ((in[i] == 0xC3) && (in[i + 1] == 0xB6)) {
            // Special case of o-umlaut in Bootes
            buf[j] = 0xC3;
            buf[j + 1] = 0x96;
            i++;
            j++;
        } else {
            buf[j] = in[i];
        }
    }
    buf[j] = '\0';
    return (char *) buf;
}

//! plot_constellation_boundaries - Draw lines around the boundaries of the constellations.
//! \param [in] s - A <chart_config> structure defining the properties of the star chart to be drawn.
//! \param [in|out] ld - A <line_drawer> structure used to draw lines on a cairo surface.

void plot_constellation_boundaries(const chart_config *s, line_drawer *ld) {
    FILE *file;
    double x_first = 0, y_first = 0;
    char line[FNAME_LENGTH], *scan, constellation[6] = "@@@@";

    // This must be set to true initially, to ensure that colour is set when we start tracing the first constellation
    int was_highlighted = 1;

    // Set up line-drawing class
    ld_pen_up(ld, GSL_NAN, GSL_NAN, NULL, 1);
    ld_label(ld, NULL, 1, 1);

    // Open file defining the celestial coordinates of the constellation boundaries
    file = fopen(SRCDIR "../data/constellations/downloads/boundaries.dat", "r");
    if (file == NULL) stch_fatal(__FILE__, __LINE__, "Could not open constellation boundary data");

    while ((!feof(file)) && (!ferror(file))) {
        double ra, dec, x, y;
        file_readline(file, line, sizeof line);
        if ((line[0] == '#') || (strlen(line) < 28)) continue; // Comment line
        scan = line + 0;
        while ((scan[0] > '\0') && (scan[0] <= ' ')) scan++;
        ra = get_float(scan, NULL);
        scan = line + 12;
        while ((scan[0] > '\0') && (scan[0] <= ' ')) scan++;
        dec = get_float(scan, NULL);
        if (line[11] == '-') dec = -dec;

        plane_project(&x, &y, s, ra * M_PI / 12, dec * M_PI / 180, epoch_j2000, 0);

        if (s->zodiacal_only && (strncmp(line + 23, "AQR ", 4) != 0) && (strncmp(line + 23, "ARI ", 4) != 0) &&
            (strncmp(line + 23, "LEO ", 4) != 0) && (strncmp(line + 23, "CNC ", 4) != 0) &&
            (strncmp(line + 23, "CAP ", 4) != 0) && (strncmp(line + 23, "GEM ", 4) != 0) &&
            (strncmp(line + 23, "LIB ", 4) != 0) && (strncmp(line + 23, "OPH ", 4) != 0) &&
            (strncmp(line + 23, "TAU ", 4) != 0) && (strncmp(line + 23, "SGR ", 4) != 0) &&
            (strncmp(line + 23, "SCO ", 4) != 0) && (strncmp(line + 23, "VIR ", 4) != 0) &&
            (strncmp(line + 23, "PSC ", 4) != 0))
            continue;
        if ((s->zodiacal_only == SW_ZODIACAL_EXCLUDE_OPHIUCHUS) && (strncmp(line + 23, "OPH ", 4) == 0))
            continue;

        if (strncmp(line + 23, constellation, 4) != 0) {
            if (constellation[0] != '@') { ld_point(ld, x_first, y_first, NULL); }
            constellation[0] = line[23];
            constellation[1] = line[24];
            constellation[2] = line[25];
            constellation[3] = line[26];
            constellation[4] = '\0';
            ld_pen_up(ld, GSL_NAN, GSL_NAN, NULL, 1);
            x_first = x;
            y_first = y;

            // Set the line colour and width for the boundary of this constellation
            if (strncmp(constellation, s->constellation_highlight, 3) == 0) {
                cairo_set_source_rgba(s->cairo_draw,
                                      s->star_col.red, s->star_col.grn, s->star_col.blu,
                                      s->star_col.alpha);
                cairo_set_line_width(s->cairo_draw, 2 * s->line_width_base);
                was_highlighted = 1;
            } else if (was_highlighted) {
                cairo_set_source_rgba(s->cairo_draw,
                                      s->constellation_boundary_col.red,
                                      s->constellation_boundary_col.grn,
                                      s->constellation_boundary_col.blu,
                                      s->constellation_boundary_col.alpha);
                cairo_set_line_width(s->cairo_draw, 0.8 * s->line_width_base);
                was_highlighted = 0;
            }
        }

        ld_point(ld, x, y, NULL);
    }

    // Close the boundary of the final constellation
    if (constellation[0] != '@') { ld_point(ld, x_first, y_first, NULL); }

    fclose(file);
    ld_pen_up(ld, GSL_NAN, GSL_NAN, NULL, 1);
}

//! constellation_stick_file - Work out the path of the file listing the celestial coordinates of the lines which
//! make up the constellation stick figures, in the design selected for this star chart.
//! \param [in] s - A <chart_config> structure defining the properties of the star chart to be drawn.
//! \param [out] out - Character buffer, of length FNAME_LENGTH, into which to write the path of the file.

static void constellation_stick_file(const chart_config *s, char *out) {
    // Select which catalogue of constellation stick figures to use
    const char *stick_definitions = "constellation_lines_simplified_by_RA_Dec.dat";
    if (s->constellation_stick_design == SW_STICKS_REY) stick_definitions = "constellation_lines_rey_by_RA_Dec.dat";
    if (s->constellation_stick_design == SW_STICKS_IAU) stick_definitions = "constellation_lines_iau_by_RA_Dec.dat";

    snprintf(out, FNAME_LENGTH, "%s%s%s",
             SRCDIR,
             "../data/constellations/process_stick_figures/output/",
             stick_definitions);
}

//! read_stick_end_points - Read the end points of one line of a constellation stick figure, from a line of the file
//! listing stick figures by RA and Dec, and move each star to its position at the epoch of the star chart.
//! \param [in] s - A <chart_config> structure defining the properties of the star chart to be drawn.
//! \param [in] scan - The line of the stick figure file, starting from the first numerical column
//! \param [out] ra0 - Right ascension of the start of the line; radians; J2000.0 equinox
//! \param [out] dec0 - Declination of the start of the line; radians; J2000.0 equinox
//! \param [out] ra1 - Right ascension of the end of the line; radians; J2000.0 equinox
//! \param [out] dec1 - Declination of the end of the line; radians; J2000.0 equinox

static void read_stick_end_points(const chart_config *s, const char *scan,
                                  double *ra0, double *dec0, double *ra1, double *dec1) {
    // Columns are: RA0, Dec0, RA1, Dec1 (degrees; epoch J2000.0), then the proper motions of the two stars,
    // pmRA0, pmDec0, pmRA1, pmDec1 (mas/yr; pmRA is mu_alpha * cos(delta)). Older versions of the data file lack
    // the proper motion columns; <get_float> then returns zero, and the stars are not moved.
    double values[8];
    for (int i = 0; i < 8; i++) {
        values[i] = get_float(scan, NULL);
        scan = next_word(scan);
    }
    const double deg = M_PI / 180;
    const double mas = deg / 3600 / 1000;

    proper_motion_propagate(values[0] * deg, values[1] * deg, values[4] * mas, values[5] * mas,
                            s->julian_date_tt, ra0, dec0);
    proper_motion_propagate(values[2] * deg, values[3] * deg, values[6] * mas, values[7] * mas,
                            s->julian_date_tt, ra1, dec1);
}

//! plot_constellation_sticks - Draw stick figures to represent the constellations.
//! \param [in] s - A <chart_config> structure defining the properties of the star chart to be drawn.
//! \param [in|out] ld - A <line_drawer> structure used to draw lines on a cairo surface.

void plot_constellation_sticks(const chart_config *s, line_drawer *ld) {
    FILE *file;
    char line[FNAME_LENGTH];

    // Set up line-drawing class
    ld_pen_up(ld, GSL_NAN, GSL_NAN, NULL, 1);
    ld_label(ld, NULL, 1, 1);

    // Set line colour
    ld_pen_up(ld, GSL_NAN, GSL_NAN, NULL, 1);
    cairo_set_source_rgba(
        s->cairo_draw,
        s->constellation_stick_col.red, s->constellation_stick_col.grn, s->constellation_stick_col.blu,
        s->constellation_stick_col.alpha);
    cairo_set_line_width(s->cairo_draw, s->constellations_sticks_line_width * s->line_width_base);

    // Open file listing constellation stick figures by celestial coordinates
    char stick_definitions_path[FNAME_LENGTH];
    constellation_stick_file(s, stick_definitions_path);
    file = fopen(stick_definitions_path, "r");
    if (file == NULL) stch_fatal(__FILE__, __LINE__, "Could not open constellation stick figures");

    // Loop over all the lines on the stick figures
    while ((!feof(file)) && (!ferror(file))) {
        double ra0, dec0, ra1, dec1, x0, y0, x1, y1;
        file_readline(file, line, sizeof line);

        // Ignore comment lines
        if (line[0] == '#') continue;
        const char *scan = line;

        // Strip spaces from left of string
        while ((scan[0] != '\0') && (scan[0] <= ' ')) scan++;

        // If we're only drawing zodiacal constellations, then filter on thise
        if (s->zodiacal_only && (strncmp(scan, "Aqua", 4) != 0) && (strncmp(scan, "Arie", 4) != 0) &&
            (strncmp(scan, "Leo ", 4) != 0) && (strncmp(scan, "Canc", 4) != 0) && (strncmp(scan, "Capr", 4) != 0) &&
            (strncmp(scan, "Gemi", 4) != 0) && (strncmp(scan, "Libr", 4) != 0) && (strncmp(scan, "Ophi", 4) != 0) &&
            (strncmp(scan, "Taur", 4) != 0) && (strncmp(scan, "Sagittar", 8) != 0) && (strncmp(scan, "Scor", 4) != 0) &&
            (strncmp(scan, "Virg", 4) != 0) && (strncmp(scan, "Pisc", 4) != 0))
            continue;
        if ((s->zodiacal_only == SW_ZODIACAL_EXCLUDE_OPHIUCHUS) && (strncmp(scan, "Ophi", 4) == 0))
            continue;

        // Scan along line to celestial coordinates
        while ((scan[0] != '\0') && (scan[0] != '-') && (scan[0] != '.') && (scan[0] != '+') &&
               ((scan[0] < '0') || (scan[0] > '9')))
            scan++;
        if (scan[0] == '\0') continue; // Blank line
        read_stick_end_points(s, scan, &ra0, &dec0, &ra1, &dec1);

        // Project ends of the line into canvas coordinates
        plane_project(&x0, &y0, s, ra0, dec0, epoch_j2000, s->constellation_show_below_horizon);
        plane_project(&x1, &y1, s, ra1, dec1, epoch_j2000, s->constellation_show_below_horizon);

        // Draw line
        ld_pen_up(ld, GSL_NAN, GSL_NAN, NULL, 1);
        ld_point(ld, x0, y0, NULL);
        ld_point(ld, x1, y1, NULL);
        ld_pen_up(ld, GSL_NAN, GSL_NAN, NULL, 1);
    }

    fclose(file);
    ld_pen_up(ld, GSL_NAN, GSL_NAN, NULL, 1);
}

//! constellation_boundaries - The boundaries of all the constellations, each stored as a closed polygon. Serpens is
//! made up of two separate polygons.
typedef struct {
    //! The number of polygons
    int count;

    //! The index of the first vertex of each polygon within <ra> and <dec>. Polygon <i> ends just before vertex
    //! <first_vertex[i + 1]>.
    int *first_vertex;

    //! The vertices of all the polygons (RA in hours; declination in degrees; J2000)
    double *ra, *dec;

    //! The abbreviation of the constellation each polygon belongs to (e.g. AND, or SER1 for Serpens Caput)
    char (*abbrev)[6];
} constellation_boundaries;

//! constellation_stick - A line on one of the constellation stick figures
typedef struct {
    //! The end points of the line (RA in hours; declination in degrees; J2000.0 equinox; at the chart's epoch)
    double ra0, dec0, ra1, dec1;

    //! The end points of the line (star chart angular coordinates), which are NaN if they cannot be projected
    double x0, y0, x1, y1;
} constellation_stick;

//! name_grid_point - A point on a regular grid covering the star chart, at which a constellation name could be placed
typedef struct {
    //! The position of the point (star chart angular coordinates)
    double x, y;

    //! The position of the point (RA in hours; declination in degrees; J2000)
    double ra, dec;

    //! The area of sky covered by the grid cell centred on this point (steradians)
    double area;
} name_grid_point;

//! read_constellation_boundaries - Read the polygons which make up the boundaries of the constellations.
//! \return - The boundaries of all the constellations. These should be freed with <free_constellation_boundaries>.

static constellation_boundaries read_constellation_boundaries() {
    constellation_boundaries out = {0, NULL, NULL, NULL, NULL};
    int vertex_count = 0, vertex_alloc = 16384, polygon_alloc = 128;
    char line[FNAME_LENGTH], constellation[6] = "@@@@";

    out.first_vertex = malloc((polygon_alloc + 1) * sizeof(int));
    out.abbrev = malloc(polygon_alloc * sizeof(*out.abbrev));
    out.ra = malloc(vertex_alloc * sizeof(double));
    out.dec = malloc(vertex_alloc * sizeof(double));
    if ((out.first_vertex == NULL) || (out.abbrev == NULL) || (out.ra == NULL) || (out.dec == NULL)) {
        stch_fatal(__FILE__, __LINE__, "Malloc fail");
        exit(1);
    }

    FILE *file = fopen(SRCDIR "../data/constellations/downloads/boundaries.dat", "r");
    if (file == NULL) stch_fatal(__FILE__, __LINE__, "Could not open constellation boundary data");

    while ((!feof(file)) && (!ferror(file))) {
        file_readline(file, line, sizeof line);
        if ((line[0] == '#') || (strlen(line) < 28)) continue; // Comment line

        // Read the position of this vertex, in the same format as in <plot_constellation_boundaries>
        const char *scan = line + 0;
        while ((scan[0] > '\0') && (scan[0] <= ' ')) scan++;
        const double ra = get_float(scan, NULL);
        scan = line + 12;
        while ((scan[0] > '\0') && (scan[0] <= ' ')) scan++;
        double dec = get_float(scan, NULL);
        if (line[11] == '-') dec = -dec;

        // Each time the constellation abbreviation changes, start a new polygon
        if (strncmp(line + 23, constellation, 4) != 0) {
            memcpy(constellation, line + 23, 4);
            constellation[4] = '\0';
            if (out.count >= polygon_alloc) {
                polygon_alloc *= 2;
                out.first_vertex = realloc(out.first_vertex, (polygon_alloc + 1) * sizeof(int));
                out.abbrev = realloc(out.abbrev, polygon_alloc * sizeof(*out.abbrev));
                if ((out.first_vertex == NULL) || (out.abbrev == NULL)) {
                    stch_fatal(__FILE__, __LINE__, "Malloc fail");
                    exit(1);
                }
            }
            out.first_vertex[out.count] = vertex_count;
            strcpy(out.abbrev[out.count], constellation);
            for (int i = 3; (i >= 0) && (out.abbrev[out.count][i] == ' '); i--) out.abbrev[out.count][i] = '\0';
            out.count++;
        }

        // Add this vertex to the current polygon
        if (vertex_count >= vertex_alloc) {
            vertex_alloc *= 2;
            out.ra = realloc(out.ra, vertex_alloc * sizeof(double));
            out.dec = realloc(out.dec, vertex_alloc * sizeof(double));
            if ((out.ra == NULL) || (out.dec == NULL)) {
                stch_fatal(__FILE__, __LINE__, "Malloc fail");
                exit(1);
            }
        }
        out.ra[vertex_count] = ra;
        out.dec[vertex_count] = dec;
        vertex_count++;
    }
    fclose(file);

    // Mark the end of the last polygon
    out.first_vertex[out.count] = vertex_count;
    return out;
}

//! free_constellation_boundaries - Free the storage used by a <constellation_boundaries> structure.
//! \param [in|out] b - The structure to free.

static void free_constellation_boundaries(constellation_boundaries *b) {
    free(b->first_vertex);
    free(b->abbrev);
    free(b->ra);
    free(b->dec);
    b->count = 0;
}

//! wrap_ra_difference - Wrap a difference between two right ascensions into the range -12 to 12 hours.
//! \param [in] delta - The difference between two right ascensions (hours).
//! \return - The same difference, wrapped into the range -12 to 12 hours.

static double wrap_ra_difference(const double delta) {
    return delta - 24 * floor((delta + 12) / 24);
}

//! boundary_contains - Test whether a point on the sky lies inside the boundary of a constellation. We count how many
//! times a line running due north from the point, along its line of RA, crosses the boundary. The point lies inside
//! if this number is odd, except in the case of polygons which contain the north celestial pole. For these, the line
//! ends inside the polygon, and so the test is reversed.
//! \param [in] b - The boundaries of all the constellations.
//! \param [in] polygon - The index of the polygon to test against.
//! \param [in] ra - The right ascension of the point (hours; J2000).
//! \param [in] dec - The declination of the point (degrees; J2000).
//! \return - Boolean indicating whether the point lies inside the polygon.

static int boundary_contains(const constellation_boundaries *b, const int polygon, const double ra, const double dec) {
    const int start = b->first_vertex[polygon];
    const int count = b->first_vertex[polygon + 1] - start;
    int crossings = 0;
    double winding = 0;

    for (int i = 0; i < count; i++) {
        const int j0 = start + i;
        const int j1 = start + ((i + 1) % count);

        // The RA of each end of this edge, relative to the point being tested
        const double a0 = wrap_ra_difference(b->ra[j0] - ra);
        const double a1 = wrap_ra_difference(b->ra[j1] - ra);

        // Keep track of how far the boundary winds around the pole
        winding += wrap_ra_difference(b->ra[j1] - b->ra[j0]);

        // Does this edge cross the line of RA through the point (rather than the line 12 hours away from it)?
        if (((a0 > 0) != (a1 > 0)) && (fabs(a1 - a0) < 12)) {
            // Work out the declination at which the edge crosses the line of RA, and whether that is north of the point
            const double dec_cross = b->dec[j0] + (b->dec[j1] - b->dec[j0]) * a0 / (a0 - a1);
            if (dec_cross > dec) crossings++;
        }
    }

    // A polygon which winds all the way around the sky must contain one of the poles. The total winding is positive
    // or negative depending on the direction in which the boundary is listed, so we work out which pole it contains
    // from the point on the boundary which is furthest north or south.
    int contains_north_pole = 0;
    if (fabs(winding) > 12) {
        double dec_min = 90, dec_max = -90;
        for (int i = 0; i < count; i++) {
            dec_min = gsl_min(dec_min, b->dec[start + i]);
            dec_max = gsl_max(dec_max, b->dec[start + i]);
        }
        contains_north_pole = (dec_max > -dec_min);
    }

    return (crossings % 2) ^ contains_north_pole;
}

//! find_boundary_containing - Find which constellation boundary polygon contains a point on the sky.
//! \param [in] b - The boundaries of all the constellations.
//! \param [in] ra - The right ascension of the point (hours; J2000).
//! \param [in] dec - The declination of the point (degrees; J2000).
//! \return - The index of the polygon containing the point, or -1 if none does.

static int find_boundary_containing(const constellation_boundaries *b, const double ra, const double dec) {
    for (int i = 0; i < b->count; i++) {
        if (boundary_contains(b, i, ra, dec)) return i;
    }
    return -1;
}

//! boundary_area - Work out the area of sky enclosed by the boundary of a constellation. We integrate the sine of
//! the declination with respect to RA around the boundary, which gives the area between the boundary and the north
//! celestial pole. For polygons which contain one of the poles, the area is measured from the pole it contains.
//! \param [in] b - The boundaries of all the constellations.
//! \param [in] polygon - The index of the polygon to measure.
//! \return - The area enclosed by the polygon (steradians).

static double boundary_area(const constellation_boundaries *b, const int polygon) {
    const int start = b->first_vertex[polygon];
    const int count = b->first_vertex[polygon + 1] - start;
    double integral = 0, winding = 0;

    for (int i = 0; i < count; i++) {
        const int j0 = start + i;
        const int j1 = start + ((i + 1) % count);
        const double delta_ra = wrap_ra_difference(b->ra[j1] - b->ra[j0]) * M_PI / 12;
        integral += delta_ra * (sin(b->dec[j0] * M_PI / 180) + sin(b->dec[j1] * M_PI / 180)) / 2;
        winding += delta_ra;
    }

    // For polygons which wind around a pole, the integral is the area of the cap between the boundary and the
    // equator; the area of the polygon is the rest of that hemisphere
    if (fabs(winding) > M_PI) return 2 * M_PI - fabs(integral);
    return fabs(integral);
}

//! unit_vector - Convert celestial coordinates into a unit vector
//! \param [in] ra - Right ascension (radians)
//! \param [in] dec - Declination (radians)
//! \param [out] out - The three components of the unit vector

static void unit_vector(const double ra, const double dec, double *out) {
    out[0] = cos(ra) * cos(dec);
    out[1] = sin(ra) * cos(dec);
    out[2] = sin(dec);
}

//! read_constellation_sticks - Read the lines which make up the constellation stick figures, in the design selected
//! for this star chart, and project them onto the star chart.
//! \param [in] s - A <chart_config> structure defining the properties of the star chart to be drawn.
//! \param [out] count_out - The number of lines read.
//! \return - The lines of the stick figures. These should be freed by the caller.

static constellation_stick *read_constellation_sticks(const chart_config *s, int *count_out) {
    char line[FNAME_LENGTH];
    int count = 0, alloc = 1024;
    constellation_stick *out = malloc(alloc * sizeof(constellation_stick));
    if (out == NULL) {
        stch_fatal(__FILE__, __LINE__, "Malloc fail");
        exit(1);
    }

    char stick_definitions_path[FNAME_LENGTH];
    constellation_stick_file(s, stick_definitions_path);
    FILE *file = fopen(stick_definitions_path, "r");
    if (file == NULL) stch_fatal(__FILE__, __LINE__, "Could not open constellation stick figures");

    while ((!feof(file)) && (!ferror(file))) {
        file_readline(file, line, sizeof line);
        if (line[0] == '#') continue; // Comment line

        // Scan along line to celestial coordinates, in the same format as in <plot_constellation_sticks>
        const char *scan = line;
        while ((scan[0] != '\0') && (scan[0] != '-') && (scan[0] != '.') && (scan[0] != '+') &&
               ((scan[0] < '0') || (scan[0] > '9')))
            scan++;
        if (scan[0] == '\0') continue; // Blank line

        if (count >= alloc) {
            alloc *= 2;
            out = realloc(out, alloc * sizeof(constellation_stick));
            if (out == NULL) {
                stch_fatal(__FILE__, __LINE__, "Malloc fail");
                exit(1);
            }
        }

        // Read end points, at the epoch of the star chart, in radians
        constellation_stick *item = &out[count];
        double ra0, dec0, ra1, dec1;
        read_stick_end_points(s, scan, &ra0, &dec0, &ra1, &dec1);

        // Store end points with RA in hours and Dec in degrees
        item->ra0 = ra0 * 12 / M_PI;
        item->dec0 = dec0 * 180 / M_PI;
        item->ra1 = ra1 * 12 / M_PI;
        item->dec1 = dec1 * 180 / M_PI;

        plane_project(&item->x0, &item->y0, s, ra0, dec0, epoch_j2000, 0);
        plane_project(&item->x1, &item->y1, s, ra1, dec1, epoch_j2000, 0);
        count++;
    }
    fclose(file);

    *count_out = count;
    return out;
}

//! make_name_grid - Make a regular grid of points covering the star chart, at which constellation names could be
//! placed. Points which cannot be projected onto the sky are left out.
//! \param [in] s - A <chart_config> structure defining the properties of the star chart to be drawn.
//! \param [out] count_out - The number of points in the grid.
//! \return - The points in the grid. These should be freed by the caller.

static name_grid_point *make_name_grid(const chart_config *s, int *count_out) {
    // The number of grid points across the width of the chart
    const int columns = 40;
    const double step = (s->x_max - s->x_min) / columns;
    const int rows = (int) floor((s->y_max - s->y_min) / step);

    name_grid_point *out = malloc(gsl_max(1, columns * rows) * sizeof(name_grid_point));
    if (out == NULL) {
        stch_fatal(__FILE__, __LINE__, "Malloc fail");
        exit(1);
    }

    int count = 0;
    for (int i = 0; i < columns; i++)
        for (int j = 0; j < rows; j++) {
            const double x = s->x_min + (i + 0.5) * step;
            const double y = s->y_min + (j + 0.5) * step;

            // Work out the celestial coordinates of this point
            double ra, dec;
            inv_plane_project(&ra, &dec, epoch_j2000, s, x, y);

            // Check that the point projects back to where it started; if not, it is not a point on the sky
            double x_check, y_check;
            plane_project(&x_check, &y_check, s, ra, dec, epoch_j2000, 0);
            if ((!gsl_finite(x_check)) || (!gsl_finite(y_check)) ||
                (fabs(x_check - x) > step * 0.01) || (fabs(y_check - y) > step * 0.01)) {
                continue;
            }

            // Work out the area of sky covered by this grid cell, from the vectors along its two sides
            double ra_x, dec_x, ra_y, dec_y, v0[3], vx[3], vy[3];
            inv_plane_project(&ra_x, &dec_x, epoch_j2000, s, x + step, y);
            inv_plane_project(&ra_y, &dec_y, epoch_j2000, s, x, y + step);
            unit_vector(ra, dec, v0);
            unit_vector(ra_x, dec_x, vx);
            unit_vector(ra_y, dec_y, vy);
            const double ax = vx[0] - v0[0], ay = vx[1] - v0[1], az = vx[2] - v0[2];
            const double bx = vy[0] - v0[0], by = vy[1] - v0[1], bz = vy[2] - v0[2];
            double area = sqrt(gsl_pow_2(ay * bz - az * by) + gsl_pow_2(az * bx - ax * bz) +
                               gsl_pow_2(ax * by - ay * bx));
            if (!gsl_finite(area)) area = 0;

            out[count] = (name_grid_point){x, y, ra * 12 / M_PI, dec * 180 / M_PI, area};
            count++;
        }

    *count_out = count;
    return out;
}

//! distance_to_segment - Work out the distance of a point from a line segment
//! \param [in] x - The x coordinate of the point
//! \param [in] y - The y coordinate of the point
//! \param [in] x0 - The x coordinate of the start of the line segment
//! \param [in] y0 - The y coordinate of the start of the line segment
//! \param [in] x1 - The x coordinate of the end of the line segment
//! \param [in] y1 - The y coordinate of the end of the line segment
//! \return - The distance of the point from the nearest point on the line segment

static double distance_to_segment(const double x, const double y, const double x0, const double y0,
                                  const double x1, const double y1) {
    const double dx = x1 - x0, dy = y1 - y0;
    const double length_squared = dx * dx + dy * dy;
    double t = (length_squared > 0) ? (((x - x0) * dx + (y - y0) * dy) / length_squared) : 0;
    t = gsl_max(0, gsl_min(1, t));
    return hypot(x - (x0 + t * dx), y - (y0 + t * dy));
}

//! compare_penalties - Sort label positions into order of increasing penalty
//! \param [in] a_void - First label position to compare
//! \param [in] b_void - Second label position to compare
//! \return - Comparison of the penalties of the two positions

static int compare_penalties(const void *a_void, const void *b_void) {
    const label_position *a = a_void;
    const label_position *b = b_void;
    if (a->penalty < b->penalty) return -1;
    if (a->penalty > b->penalty) return 1;
    return 0;
}

//! constellation_name_grid_positions - Work out extra positions at which a constellation's name could be placed, in
//! addition to the hand-picked positions listed in the name_places data file. Within any part of the constellation's
//! boundary which falls within the star chart, we try each of the points on a regular grid, preferring those which
//! are closest to the constellation's stick figure. The label arranger rejects any positions where the label would
//! overlap the stick figure or other things on the chart, so the name is placed in clear space as close as possible
//! to the stick figure.
//! \param [in] s - A <chart_config> structure defining the properties of the star chart to be drawn.
//! \param [in] boundaries - The boundaries of all the constellations.
//! \param [in] polygon - The index of the boundary polygon of the constellation being labelled.
//! \param [in] sticks - The lines of all the constellation stick figures.
//! \param [in] stick_count - The number of lines in <sticks>.
//! \param [in] grid - The points on the regular grid covering the star chart.
//! \param [in] grid_count - The number of points in <grid>.
//! \param [in] anchor_x - The x position to measure distances from, if the constellation has no stick figure
//! \param [in] anchor_y - The y position to measure distances from, if the constellation has no stick figure
//! \param [in] base_penalty - The penalty to give the best of these positions. Each is given a higher penalty
//! according to its distance from the stick figure.
//! \param [out] out - The array into which to write the positions, which must have room for <max_count> entries.
//! \param [in] max_count - The maximum number of positions to return. The best positions are kept.
//! \param [out] area_count_out - The number of grid points inside the constellation, before any are discarded to
//! keep within <max_count>.
//! \param [out] area_out - The area of sky covered by the grid cells inside the constellation (steradians). This
//! indicates how much of the constellation is visible on the chart.
//! \return - The number of positions written to <out>.

static int constellation_name_grid_positions(const chart_config *s, const constellation_boundaries *boundaries,
                                             const int polygon, const constellation_stick *sticks,
                                             const int stick_count, const name_grid_point *grid,
                                             const int grid_count, const double anchor_x, const double anchor_y,
                                             const double base_penalty, label_position *out, const int max_count,
                                             int *area_count_out, double *area_out) {
    // Find which of the grid points lie inside the constellation
    int area_count = 0;
    double area = 0;
    int *inside = malloc(gsl_max(1, grid_count) * sizeof(int));
    if (inside == NULL) {
        stch_fatal(__FILE__, __LINE__, "Malloc fail");
        exit(1);
    }
    for (int i = 0; i < grid_count; i++) {
        if (boundary_contains(boundaries, polygon, grid[i].ra, grid[i].dec)) {
            inside[area_count++] = i;
            area += grid[i].area;
        }
    }
    *area_count_out = area_count;
    *area_out = area;
    if (area_count == 0) {
        free(inside);
        return 0;
    }

    // Find the lines of this constellation's stick figure: those with at least one end inside its boundary
    int own_stick_count = 0;
    int *own_sticks = malloc(gsl_max(1, stick_count) * sizeof(int));
    if (own_sticks == NULL) {
        stch_fatal(__FILE__, __LINE__, "Malloc fail");
        exit(1);
    }
    for (int i = 0; i < stick_count; i++) {
        const constellation_stick *l = &sticks[i];
        if ((!gsl_finite(l->x0)) || (!gsl_finite(l->y0)) || (!gsl_finite(l->x1)) || (!gsl_finite(l->y1))) continue;
        if (boundary_contains(boundaries, polygon, l->ra0, l->dec0) ||
            boundary_contains(boundaries, polygon, l->ra1, l->dec1)) {
            own_sticks[own_stick_count++] = i;
        }
    }

    // Distances are measured in units of 1/30 of the width of the chart, so that a position this much further from
    // the stick figure carries a penalty one higher
    const double distance_unit = (s->x_max - s->x_min) / 30;

    // Score each grid point inside the constellation by its distance from the stick figure
    label_position *positions = malloc(area_count * sizeof(label_position));
    if (positions == NULL) {
        stch_fatal(__FILE__, __LINE__, "Malloc fail");
        exit(1);
    }
    for (int k = 0; k < area_count; k++) {
        const name_grid_point *g = &grid[inside[k]];
        double distance = GSL_POSINF;
        for (int m = 0; m < own_stick_count; m++) {
            const constellation_stick *l = &sticks[own_sticks[m]];
            distance = gsl_min(distance, distance_to_segment(g->x, g->y, l->x0, l->y0, l->x1, l->y1));
        }
        if (own_stick_count == 0) {
            distance = (gsl_finite(anchor_x) && gsl_finite(anchor_y)) ? hypot(g->x - anchor_x, g->y - anchor_y) : 0;
        }
        positions[k] = (label_position){g->x, g->y, 0, 0, 0, 0, 0, base_penalty + distance / distance_unit};
    }

    // Keep the best positions
    qsort(positions, area_count, sizeof(label_position), compare_penalties);
    const int count = (int) gsl_min(area_count, max_count);
    memcpy(out, positions, count * sizeof(label_position));

    free(positions);
    free(own_sticks);
    free(inside);
    return count;
}

//! plot_constellation_names - Write the names of the constellations on the star chart. Each name is placed at the
//! first of its hand-picked positions (listed in the name_places data file) where it fits without overlapping
//! anything else on the chart. If none of these work, it is placed at whichever point within the visible part of the
//! constellation's boundary is clear and closest to its stick figure.
//! \param [in] s - A <chart_config> structure defining the properties of the star chart to be drawn.
//! \param [in|out] page - A <cairo_page> structure defining the cairo drawing context.

void plot_constellation_names(chart_config *s, cairo_page *page) {
    FILE *file;
    char line[FNAME_LENGTH];

    // The maximum number of hand-picked positions we read for each constellation
    const int max_hand_picked = 16;

    // The maximum number of positions within the constellation's boundary we try, in addition
    const int max_grid_positions = 200;

    // Constellations with no hand-picked position within the chart are only labelled if at least this many points
    // on the grid fall within their boundary, so that we do not label tiny slivers of constellations at the edges
    const int min_grid_area = 12;

    // Constellations with at least this fraction of their area visible on the chart are always labelled, even if
    // there is no clear space for their names. Others are only labelled if their names fit without overlapping
    // anything, since a constellation which is mostly off the edge of the chart matters less than the stars which
    // are on it.
    const double must_display_visible_fraction = 0.5;

    // Names which are not always displayed may still overlap things, if there is no clear space for them, provided
    // the cost of doing so is no more than this. This allows a name to cross a few constellation boundaries, which
    // are drawn faintly, or to cover one faint star, but not to run along a stick figure, nor to cover a bright star
    // or another label. See <chart_label_collision_cost> for how the cost is calculated.
    const double tolerated_collision_cost = 0.25;

    // Read the data we need to place labels within the boundaries of constellations
    constellation_boundaries boundaries = read_constellation_boundaries();
    int stick_count = 0, grid_count = 0;
    constellation_stick *sticks = read_constellation_sticks(s, &stick_count);
    name_grid_point *grid = make_name_grid(s, &grid_count);

    strcpy(line, SRCDIR "../data/constellations/name_places.dat");
    if (s->language == SW_LANG_FRENCH) strcpy(line, SRCDIR "../data/constellations/name_places_fr.dat");
    file = fopen(line, "r");
    if (file == NULL) stch_fatal(__FILE__, __LINE__, "Could not open constellation name data");

    while ((!feof(file)) && (!ferror(file))) {
        file_readline(file, line, sizeof line);
        if (line[0] == '#') continue; // Comment line
        const char *scan = line;
        while ((scan[0] > '\0') && (scan[0] <= ' ')) scan++;
        const char *name = scan;
        if (scan[0] == '\0') continue; // Blank line
        scan = next_word(scan);

        if (s->zodiacal_only && (strncmp(name, "Aqua", 4) != 0) && (strncmp(name, "Arie", 4) != 0) &&
            (strncmp(name, "Leo ", 4) != 0) && (strncmp(name, "Canc", 4) != 0) && (strncmp(name, "Capr", 4) != 0) &&
            (strncmp(name, "Gemi", 4) != 0) && (strncmp(name, "Libr", 4) != 0) && (strncmp(name, "Ophi", 4) != 0) &&
            (strncmp(name, "Taur", 4) != 0) && (strncmp(name, "Sagittar", 8) != 0) && (strncmp(name, "Scor", 4) != 0) &&
            (strncmp(name, "Virg", 4) != 0) && (strncmp(name, "Pisc", 4) != 0))
            continue;
        if ((s->zodiacal_only == SW_ZODIACAL_EXCLUDE_OPHIUCHUS) && (strncmp(name, "Ophi", 4) == 0))
            continue;

        // Collect the hand-picked candidate positions for this label which fall within the chart, in order of
        // preference. Each is given a penalty according to its rank, so the label arranger uses the preferred
        // position unless it collides with something, in which case it moves to the next-best free position.
        label_position candidates[max_hand_picked + max_grid_positions];
        int candidate_count = 0;
        int label_position_counter = 0;
        const int show_all_label_positions = 0;
        const char *label = replace_at_with_space(name);
        if (s->constellations_capitalise) label = string_capitalise((unsigned char *) label);

        // The first hand-picked position tells us which constellation boundary this label belongs to
        double ra_first = GSL_NAN, dec_first = GSL_NAN, x_first = GSL_NAN, y_first = GSL_NAN;

        while ((scan[0] != '\0') && (label_position_counter < max_hand_picked)) {
            double x, y;
            label_position_counter++;

            // Read candidate position for this label
            const double ra = get_float(scan, NULL);
            scan = next_word(scan);
            const double dec = get_float(scan, NULL);
            scan = next_word(scan);
            plane_project(&x, &y, s, ra * M_PI / 12, dec * M_PI / 180, epoch_j2000, 0);
            if (label_position_counter == 1) {
                ra_first = ra;
                dec_first = dec;
                x_first = x;
                y_first = y;
            }
            if ((x < s->x_min) || (x > s->x_max) || (y < s->y_min) || (y > s->y_max)) {
                continue;
            }

            // When debugging, show every candidate position as a separate numbered label
            if (show_all_label_positions) {
                char label_buffer[FNAME_LENGTH];
                snprintf(label_buffer, FNAME_LENGTH, "%d) %s", label_position_counter, label);
                chart_label_buffer(page, s, s->constellation_label_col, label_buffer,
                                   &(label_position){x, y, 0, 0, 0, 0, 0},
                                   1, 0, s->constellations_label_shadow,
                                   1.4 * s->constellations_label_size * s->label_font_size_scaling,
                                   0, 1, 0, 0, 1, 1);
                continue;
            }

            candidates[candidate_count] = (label_position){x, y, 0, 0, 0, 0, 0, candidate_count};
            candidate_count++;
        }
        if (show_all_label_positions) continue;

        // Add further candidate positions within the part of the constellation's boundary which is visible, ranked
        // after all the hand-picked positions
        const int hand_picked_count = candidate_count;
        int grid_area = 0;
        double visible_area = 0;
        const int polygon = gsl_finite(ra_first) ? find_boundary_containing(&boundaries, ra_first, dec_first) : -1;
        if (polygon >= 0) {
            candidate_count += constellation_name_grid_positions(
                s, &boundaries, polygon, sticks, stick_count, grid, grid_count, x_first, y_first,
                hand_picked_count + 1, candidates + candidate_count, max_grid_positions, &grid_area, &visible_area);
        }

        // Only label constellations which are substantially visible on the chart
        if ((hand_picked_count == 0) && (grid_area < min_grid_area)) continue;

        // Decide whether this label must be displayed, even if it overlaps other things. If we could not work out
        // which constellation boundary this label belongs to, we fall back to always displaying it.
        int must_display = 1;
        if (polygon >= 0) {
            const double visible_fraction = visible_area / boundary_area(&boundaries, polygon);
            const int highlighted = (strncmp(boundaries.abbrev[polygon], s->constellation_highlight, 3) == 0);
            must_display = highlighted ||
                           ((hand_picked_count > 0) && (visible_fraction >= must_display_visible_fraction));
        }

        // Label this constellation at whichever of its candidate positions works best
        if (candidate_count > 0) {
            chart_label_buffer(page, s, s->constellation_label_col, label,
                               candidates, candidate_count,
                               0, s->constellations_label_shadow,
                               1.4 * s->constellations_label_size * s->label_font_size_scaling,
                               0, 1, 0, 0, must_display, 1);
            chart_label_buffer_tolerate_collisions(page, tolerated_collision_cost);
        }
    }
    fclose(file);

    free(grid);
    free(sticks);
    free_constellation_boundaries(&boundaries);
}

//! constellation_object_may_be_labelled - Decide whether a star or deep sky object may be given a text label. If the
//! setting <label_constellation_highlight_only> is set, then only objects inside the highlighted constellation may
//! be labelled. Otherwise, or if no constellation is highlighted, all objects may be labelled.
//! \param [in] s - A <chart_config> structure defining the properties of the star chart to be drawn.
//! \param [in] ra - The right ascension of the object (hours; J2000).
//! \param [in] dec - The declination of the object (degrees; J2000).
//! \return - Boolean indicating whether this object may be labelled.

int constellation_object_may_be_labelled(const chart_config *s, const double ra, const double dec) {
    // The boundaries of the constellations, which are read the first time they are needed, and kept for as long as
    // the program runs
    static constellation_boundaries boundaries;
    static int boundaries_read = 0;

    if (!s->label_constellation_highlight_only) return 1;

    if (!boundaries_read) {
        boundaries = read_constellation_boundaries();
        boundaries_read = 1;
    }

    // Test the object against every polygon belonging to the highlighted constellation. Serpens has two.
    int highlight_found = 0;
    for (int i = 0; i < boundaries.count; i++) {
        if (strncmp(boundaries.abbrev[i], s->constellation_highlight, 3) != 0) continue;
        highlight_found = 1;
        if (boundary_contains(&boundaries, i, ra, dec)) return 1;
    }

    // If no constellation is highlighted, then all objects may be labelled
    return !highlight_found;
}
