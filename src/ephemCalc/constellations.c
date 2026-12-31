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

// Code used to store information about the constellations, and specifically to work out which constellation any
// particular point on the night sky lies within. We do this by calculating the winding number of the boundary of each
// constellation around the point being tested. The winding number will be zero for all constellations except for the
// one the point lies within. For this constellation, the winding number will be +/i 2pi.

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

#include <gsl/gsl_math.h>

#include "coreUtils/asciiDouble.h"
#include "coreUtils/errorReport.h"
#include "coreUtils/strConstants.h"

#include "mathsTools/sphericalTrig.h"

#include "alias.h"
#include "constellations.h"

//! constel_point - A structure representing a point on the outline of a constellation.

typedef struct {
    double RA, Dec;
} constel_point;

//! constel_desc - A structure containing the number of a constellation, and a set of points defining its outline in
//! J2000 celestial coordinates. <centre> is the approximate centre of the constellation.

typedef struct {
    constel_point point[1024];
    constel_point centre;
    int ShortNameSet, LongNameSet, Npoints;
    char ShortName[6], LongName[64];
} constel_desc;

//! constel_desc constel_data - Storage for the 88 constellations which make up the night sky
#define MAX_CONSTELLATIONS 90
static constel_desc constel_data[MAX_CONSTELLATIONS];

//! Nconstel - A counter for the number of constellations we have loaded so far
static int Nconstel = 0;

//! dWind - Work out the change in azimuth winding number along the line segment (RA0, Dec0) to (RA1, Dec1), as seen
//! from (RA, Dec).
//! \param [in] RA - The right ascension of the point whose constellation we are determining (radians)
//! \param [in] Dec - The declination of the point whose constellation we are determining (radians)
//! \param [in] RA0 - The right ascension of the start of the line segment for which we are calculating d[azimuth]
//! (radians)
//! \param [in] Dec0 - The declination of the start of the line segment for which we are calculating d[azimuth]
//! (radians)
//! \param [in] RA1 - The right ascension of the end of the line segment for which we are calculating d[azimuth]
//! (radians)
//! \param [in] Dec1 - The declination of the end of the line segment for which we are calculating d[azimuth] (radians)
//! \return Change in azimuth (or winding number) (radians)

static double dWind(const double RA, const double Dec,
                    const double RA0, const double Dec0,
                    const double RA1, const double Dec1) {
    const double xA0 = sin(RA0) * cos(Dec0);
    const double xA1 = sin(RA1) * cos(Dec1);
    const double yA0 = cos(RA0) * cos(Dec0);
    const double yA1 = cos(RA1) * cos(Dec1);
    const double zA0 = sin(Dec0);
    const double zA1 = sin(Dec1);

    const double xB0 = xA0 * cos(-RA) + yA0 * sin(-RA);
    const double xB1 = xA1 * cos(-RA) + yA1 * sin(-RA);
    const double yB0 = xA0 * sin(RA) + yA0 * cos(-RA);
    const double yB1 = xA1 * sin(RA) + yA1 * cos(-RA);
    const double zB0 = zA0;
    const double zB1 = zA1;

    const double a = (M_PI / 2) - Dec;

    const double xC0 = xB0;
    const double xC1 = xB1;
    const double yC0 = yB0 * cos(-a) + zB0 * sin(-a);
    const double yC1 = yB1 * cos(-a) + zB1 * sin(-a);
    // double zC0 = yB0*sin(  a) + zB0*cos(- a);
    // double zC1 = yB1*sin(  a) + zB1*cos(- a);

    double dW;

    dW = atan2(xC0, yC0) - atan2(xC1, yC1);
    while (dW < -M_PI) dW += 2 * M_PI;
    while (dW > M_PI) dW -= 2 * M_PI;
    return dW;
}

//! constellations_init - Initialise the constellations module. Load the constellation boundaries from disk.

void constellations_init() {
    FILE *file;
    char line[FNAME_LENGTH], *scan;
    char constellation[6] = "@@@"; // Name of constellation we're currently reading in

    Nconstel = 0; // Constellation counter. NB: This is 1 when we're reading in constel_data[0]

    // Scan through catalogue of constellation boundaries
    {
        char in_path[FNAME_LENGTH];
        snprintf(in_path, FNAME_LENGTH, "%s", SRCDIR "../data/constellations/downloads/boundaries.dat");
        file = fopen(in_path, "rt");
        if (file == NULL) {
            char buffer[LSTR_LENGTH];
            snprintf(buffer, LSTR_LENGTH, "Could not open constellation boundary data from <%s>.", in_path);
            ephem_fatal(__FILE__, __LINE__, buffer);
            exit(1);
        }
    }

    // Loop over lines of constellation boundary data
    while ((!feof(file)) && (!ferror(file))) {
        double ra, dec;
        file_readline(file, line, sizeof line);
        if ((line[0] == '#') || (strlen(line) < 28)) continue; // Comment line
        scan = line + 0;
        while ((scan[0] > '\0') && (scan[0] <= ' ')) scan++;
        ra = get_float(scan, NULL);
        scan = line + 12;
        while ((scan[0] > '\0') && (scan[0] <= ' ')) scan++;
        dec = get_float(scan, NULL);
        if (line[11] == '-') dec = -dec;

        // If constellation name has changed since previous entry, we have a new constellation.
        if (strncmp(line + 23, constellation, 4) != 0) {
            Nconstel++; // Advance constellation counter

            // Check for data structure overflow
            if (Nconstel >= MAX_CONSTELLATIONS) {
                ephem_fatal(__FILE__, __LINE__, "Too many constellations; bound_20.dat is probably corrupted.");
            }

            // Initialise new constellation data structure
            // Note -1 because Nconstel is 1 when reading first record, etc
            constel_data[Nconstel - 1].ShortNameSet = 1;
            constel_data[Nconstel - 1].LongNameSet = 0;
            constel_data[Nconstel - 1].Npoints = 0;

            // shortName is 4-letter constellation abbrev
            // Note, "SER1" has four letter abbrevs. Most are filed as "AND " with trailing space.
            snprintf(constel_data[Nconstel - 1].ShortName, 5, "%s", line + 23);
            snprintf(constellation, 5, "%s", line + 23);  // Most are filed as "AND " with trailing space
        }

        constel_data[Nconstel - 1].point[constel_data[Nconstel - 1].Npoints].RA = ra / 12. * M_PI;
        constel_data[Nconstel - 1].point[constel_data[Nconstel - 1].Npoints].Dec = dec / 180. * M_PI;
        constel_data[Nconstel - 1].Npoints++;
    }

    fclose(file);

    // Scan through list of full names
    {
        char in_path[FNAME_LENGTH];
        snprintf(in_path, FNAME_LENGTH, "%s", SRCDIR "../data/constellations/constellation_names.dat");
        file = fopen(in_path, "rt");
        if (file == NULL) {
            char buffer[LSTR_LENGTH];
            snprintf(buffer, LSTR_LENGTH, "Could not open constellation name data from <%s>.", in_path);
            ephem_fatal(__FILE__, __LINE__, buffer);
            exit(1);
        }
    }

    while ((!feof(file)) && (!ferror(file))) {
        char ShortName[6], LongName[64];
        int i, done;

        // Lines take the form:
        // short_name  long_name
        file_readline(file, line, sizeof line);
        if ((line[0] == '#') || (strlen(line) < 4)) continue; // Comment line

        // Read short name
        scan = line + 0;
        while ((scan[0] > '\0') && (scan[0] <= ' ')) scan++;
        for (i = 0; scan[0] > ' '; i++, scan++) ShortName[i] = *scan;

        // Pad short name to ensure it's 4 characters long to match abbreviation above
        while (i < 4) ShortName[i++] = ' ';
        ShortName[i] = '\0';

        // Read long name
        while ((scan[0] > '\0') && (scan[0] <= ' ')) scan++;
        for (i = 0; scan[0] > ' '; i++, scan++) {
            if ((*scan < 'a') && (i > 0)) LongName[i++] = ' ';
            LongName[i] = *scan;
        }
        LongName[i] = '\0';

        // Search for entry in constel_data with matching abbreviated name
        for (done = i = 0; i < Nconstel; i++) {
            if (!constel_data[i].ShortNameSet) ephem_fatal(__FILE__, __LINE__, "ShortName of constellation not set");
            if (strcmp(ShortName, constel_data[i].ShortName) == 0) {
                // If we've found constellation with matching abbreviation, insert it's long name into record
                strcpy(constel_data[i].LongName, LongName);
                constel_data[i].LongNameSet = 1;
                done = 1;
                break;
            }
        }
        if (!done) {
            sprintf(temp_err_string, "Could not find match for constellation short name '%s'", ShortName);
            ephem_fatal(__FILE__, __LINE__, temp_err_string);
        }
    }

    for (int i = 0; i < Nconstel; i++)
        if (!constel_data[i].LongNameSet) {
            sprintf(temp_err_string, "Could not find long name for constellation'%s'", constel_data[i].ShortName);
            ephem_fatal(__FILE__, __LINE__, temp_err_string);
        }

    fclose(file);

    // Work out the approximate centre of each constellation, from the average of the vectors to its boundary points
    for (int i = 0; i < Nconstel; i++) {
        double x = 0, y = 0, z = 0;
        for (int j = 0; j < constel_data[i].Npoints; j++) {
            const constel_point *p = &constel_data[i].point[j];
            x += cos(p->RA) * cos(p->Dec);
            y += sin(p->RA) * cos(p->Dec);
            z += sin(p->Dec);
        }
        constel_data[i].centre.RA = atan2(y, x);
        constel_data[i].centre.Dec = atan2(z, sqrt(x * x + y * y));
    }
}

//! constellations_search - Search for a constellation whose boundary encloses a point
//! \param [in] ra - The right ascension of the point whose constellation we are determining (radians)
//! \param [in] dec - The declination of the point whose constellation we are determining (radians)
//! \return The index of the constellation within <constel_data>, or -1 if no constellation encloses the point

static int constellations_search(const double ra, const double dec) {
    int i, outcome[Nconstel];

#pragma omp parallel for shared(outcome) private(i)
    for (i = 0; i < Nconstel; i++) {
        int j;
        double winding = 0.0;
        const double ang_sep = angDist_RADec(ra, dec, constel_data[i].centre.RA, constel_data[i].centre.Dec);

        // Winding number calculation triggers for constellation containing point opposite to (RA,DEC) as well as
        // for desired point; filter for this now. We measure the distance from the centre of the constellation, since
        // the largest constellation, Hydra, contains points more than 90 degrees from the ends of its boundary.
        if (ang_sep > M_PI / 2) {
            outcome[i] = 0;
            continue;
        }

        for (j = 0; j < constel_data[i].Npoints; j++) {
            const int k = (j + 1) % constel_data[i].Npoints;
            winding += dWind(ra, dec, constel_data[i].point[j].RA, constel_data[i].point[j].Dec,
                             constel_data[i].point[k].RA, constel_data[i].point[k].Dec);
        }

        if (fabs(winding) > M_PI) {
            outcome[i] = 1;
        } else {
            outcome[i] = 0;
        }
    }

    // Work out which constellation produced a positive outcome
    for (i = 0; i < Nconstel; i++) {
        if (outcome[i]) return i;
    }

    // No constellation produced a positive outcome
    return -1;
}

//! constellations_fetch - Determine which constellation a point lies within
//! \param [in] ra - The right ascension of the point whose constellation we are determining (radians)
//! \param [in] dec - The declination of the point whose constellation we are determining (radians)
//! \return The full name of the constellation, in a static character buffer

char *constellations_fetch(const double ra, const double dec) {
    int index = constellations_search(ra, dec);

    // Neighbouring constellations are described by slightly different sets of points, leaving gaps a few arcseconds
    // wide between some of them. If the point falls within one of these, search for a constellation slightly to the
    // north or south, or to the east or west.
    if (gsl_finite(ra) && gsl_finite(dec)) {
        for (int i = 0; (index < 0) && (i < 4); i++) {
            const double offset = 0.02 * M_PI / 180 * ((i % 2) ? -1 : 1);
            index = (i < 2) ? constellations_search(ra, dec + offset)
                            : constellations_search(ra + offset / gsl_max(cos(dec), 1e-3), dec);
        }
    }

    // No constellation produced a positive outcome
    if (index < 0) return "Unknown";

    return constel_data[index].LongName;
}

//! constellations_close - Free up any memory used by the constellations module.

void constellations_close() {
}

