// sphericalTrig.c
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

#include <math.h>
#include <string.h>

#include <gsl/gsl_math.h>

#include "mathsTools/sphericalTrig.h"

//! safe_asin - Calculate the inverse sine of a number which should be in the range -1 to 1, but which may lie slightly
//! outside it because of rounding errors. This often happens at the poles of coordinate systems.
//! \param [in] x - Number to take the inverse sine of
//! \return Inverse sine (radians)

double safe_asin(const double x) {
    // Return NaN if the input is NaN
    if (!gsl_finite(x)) return GSL_NAN;
    return asin(gsl_max(-1, gsl_min(1, x)));
}

//! angDist_ABC - Calculate the angle between the lines BA and BC, measured at B
//! \param [in] xa - Cartesian coordinates of point A
//! \param [in] ya - Cartesian coordinates of point A
//! \param [in] za - Cartesian coordinates of point A
//! \param [in] xb - Cartesian coordinates of point B
//! \param [in] yb - Cartesian coordinates of point B
//! \param [in] zb - Cartesian coordinates of point B
//! \param [in] xc - Cartesian coordinates of point C
//! \param [in] yc - Cartesian coordinates of point C
//! \param [in] zc - Cartesian coordinates of point C
//! \return Angle ABC (radians)

double angDist_ABC(const double xa, const double ya, const double za,
                   const double xb, const double yb, const double zb,
                   const double xc, const double yc, const double zc) {
    // Direction vectors from B to A, and from B to C
    const double ux = xa - xb, uy = ya - yb, uz = za - zb;
    const double vx = xc - xb, vy = yc - yb, vz = zc - zb;

    // Use atan2(|u x v|, u.v) rather than the cosine rule with acos. The inverse cosine cannot resolve angles smaller
    // than about 1.5e-8 radians, and returned NaN when rounding pushed its argument below -1.
    const double sine_term = sqrt(gsl_pow_2(uy * vz - uz * vy) + gsl_pow_2(uz * vx - ux * vz) +
                                  gsl_pow_2(ux * vy - uy * vx));
    const double cosine_term = ux * vx + uy * vy + uz * vz;
    return atan2(sine_term, cosine_term);
}

//! angDist_RADec - Calculate the angular distance between (RA0, Dec0) and (RA1, Dec1)
//! \param [in] ra0 - Right ascension of the first point (radians)
//! \param [in] dec0 - Declination of the first point (radians)
//! \param [in] ra1 - Right ascension of the second point (radians)
//! \param [in] dec1 - Declination of the second point (radians)
//! \return Angular distance between two points (radians)

double angDist_RADec(const double ra0, const double dec0, const double ra1, const double dec1) {
    const double p0x = sin(ra0) * cos(dec0);
    const double p0y = cos(ra0) * cos(dec0);
    const double p0z = sin(dec0);

    const double p1x = sin(ra1) * cos(dec1);
    const double p1y = cos(ra1) * cos(dec1);
    const double p1z = sin(dec1);

    const double sep2 = gsl_pow_2(p0x - p1x) + gsl_pow_2(p0y - p1y) + gsl_pow_2(p0z - p1z);
    if (sep2 <= 0) return 0;

    // Rounding errors may make the separation of points on opposite sides of the sky slightly greater than two
    const double sep = sqrt(sep2);
    return 2 * safe_asin(sep / 2);
}

//! position_angle - Return the position angle (radians) of the great circle path from (RA1, Dec1) to (RA2, Dec2), as
//! seen at the former point. All inputs/outputs in radians.
//! \param [in] ra1 - The right ascension of the first point, radians
//! \param [in] dec1 - The declination of the first point, radians
//! \param [in] ra2 - The right ascension of the second point, radians
//! \param [in] dec2 - The declination of the second point, radians
//! \return - Position angle, radians, relative to (RA1, Dec1)

double position_angle(const double ra1, const double dec1, const double ra2, const double dec2) {
    const double a[3] = {
        cos(ra2) * cos(dec2),
        sin(ra2) * cos(dec2),
        sin(dec2)
    };

    double a2[3], a3[3];
    rotate_xy(a2, a, -ra1);
    rotate_xz(a3, a2, M_PI / 2 - dec1);

    const double azimuth = atan2(a3[1], -a3[0]);
    return azimuth;
}

//! inv_position_angle - Return the (RA, Dec) of the point that is at a distance of ang_dist from (RA1, Dec1) with
//! a position angle of PA.  All inputs/outputs in radians.
//! \param [in] ra1 - The right ascension of the first point, radians
//! \param [in] dec1 - The declination of the first point, radians
//! \param [in] pa - Position angle, radians, relative to (RA1, Dec1)
//! \param [in] ang_dist - Angular distance of requested point from (RA1, Dec1), radians
//! \param [out] ra2_out - The right ascension of the second point, radians
//! \param [out] dec2_out - The declination of the second point, radians

void inv_position_angle(const double ra1, const double dec1, const double pa, const double ang_dist,
                        double *ra2_out, double *dec2_out) {
    const double a3[3] = {
        -cos(pa) * sin(ang_dist),
        sin(pa) * sin(ang_dist),
        cos(ang_dist)
    };

    double a2[3], a[3];
    rotate_xz(a2, a3, dec1 - M_PI / 2);
    rotate_xy(a, a2, ra1);

    const double ra2 = atan2(a[1], a[0]);
    const double dec2 = asin(a[2]);

    *ra2_out = ra2;
    *dec2_out = dec2;
}

//! rotate_xy - Rotate a three-component vector about the z axis
//! \param [out] out - Rotated vector
//! \param [in] in - Vector to rotate
//! \param [in] theta - The angle to rotate around the z axis (radians)

void rotate_xy(double *out, const double *in, const double theta) {
    double t[3];
    memcpy(t, in, 3 * sizeof(double));
    out[0] = t[0] * cos(theta) + t[1] * -sin(theta);
    out[1] = t[0] * sin(theta) + t[1] * cos(theta);
    out[2] = t[2];
}

//! rotate_xz - Rotate a three-component vector about the y axis
//! \param [out] out - Rotated vector
//! \param [in] in - Vector to rotate
//! \param [in] theta - The angle to rotate around the y axis (radians)

void rotate_xz(double *out, const double *in, const double theta) {
    double t[3];
    memcpy(t, in, 3 * sizeof(double));
    out[0] = t[0] * cos(theta) + t[2] * -sin(theta);
    out[1] = t[1];
    out[2] = t[0] * sin(theta) + t[2] * cos(theta);
}

//! make_zenithal - Convert an (RA, Dec) pair into polar coordinates (angular distance, position angle) centred on a
//! reference point (RA0, Dec0). This is the first step of any zenithal (azimuthal) map projection, such as the
//! gnomonic projection, which places the reference point at the centre of the map. The reference point is
//! typically the centre of a field of view; it is only the observer's zenith if (RA0, Dec0) is set to it.
//! All input coordinates may be J2000.0 or epoch coordinates, but must all be in the same frame. If (RA0, Dec0)
//! is the observer's zenith, which is defined in epoch coordinates, then (RA, Dec) must also be epoch coordinates.
//! \param [out] zenith_angle - The angular distance of (RA, Dec) from the reference point (radians)
//! \param [out] azimuth - The azimuth of (RA, Dec) around the reference point (radians)
//! \param [in] ra - The right ascension of the point to convert (radians)
//! \param [in] dec - The declination of the point to convert (radians)
//! \param [in] ra0 - The right ascension of the reference point at the centre of the projection (radians)
//! \param [in] dec0 - The declination of the reference point at the centre of the projection (radians)

void make_zenithal(double *zenith_angle, double *azimuth, const double ra, const double dec, const double ra0,
                   const double dec0) {
    double altitude;
    const double x = cos(ra) * cos(dec);
    const double y = sin(ra) * cos(dec);
    const double z = sin(dec);
    double a[3] = {x, y, z};
    rotate_xy(a, a, -ra0);
    rotate_xz(a, a, (M_PI / 2) - dec0);

    // Work out the angle from the reference point with atan2, which is accurate at all angles. (Using asin of a[2]
    // loses precision close to the reference point, where a[2] is close to one; points within about 9 arcseconds of it
    // all came out at the reference point itself, which matters on charts only a few arcminutes wide.)
    const double distance_from_axis = hypot(a[0], a[1]);
    altitude = atan2(a[2], distance_from_axis);
    if (distance_from_axis < 1e-15) *azimuth = 0.0; // Ignore azimuth at pole!
    else *azimuth = atan2(a[1], a[0]);
    *zenith_angle = (M_PI / 2) - altitude;
}

//! find_mean_position - Return the average of a list of points on the sky
//! \param [out] ra_out - The right ascension of the average of the input points
//! \param [out] dec_out - The declination of the average of the input points
//! \param [in] ra_list - The right ascension of the first point (radians)
//! \param [in] dec_list - The declination of the first point (radians)
//! \param [in] point_count - The number of points to average

void find_mean_position(double *ra_out, double *dec_out, const double *ra_list, const double *dec_list,
                        const int point_count) {
    int i;
    double x_sum = 0, y_sum = 0, z_sum = 0;

    // Convert the points from spherical polar coordinates to Cartesian coordinates, and sum them
    for (i = 0; i < point_count; i++) {
        x_sum += cos(ra_list[i]) * cos(dec_list[i]);
        y_sum += sin(ra_list[i]) * cos(dec_list[i]);
        z_sum += sin(dec_list[i]);
    }

    // Work out the magnitude of the centroid vector
    const double mag = sqrt(gsl_pow_2(x_sum) + gsl_pow_2(y_sum) + gsl_pow_2(z_sum));

    // Convert the Cartesian coordinates into RA and Dec
    *dec_out = asin(z_sum / mag);
    *ra_out = atan2(y_sum, x_sum);
}
