// magnitudeEstimate.c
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

#define MAGNITUDEESTIMATE_C 1

#include <stdlib.h>
#include <math.h>

#include <gsl/gsl_math.h>
#include <gsl/gsl_const_mksa.h>

#include "coreUtils/errorReport.h"
#include "mathsTools/deltaT.h"
#include "mathsTools/julianDate.h"
#include "mathsTools/precession.h"
#include "mathsTools/sphericalTrig.h"

#include "alias.h"
#include "magnitudeEstimate.h"
#include "orbitalElements.h"

// The maximum object ID for which we hold tables of data for estimating brightness
#define MAX_BODYID 128

// Array of the albedos of objects (geometric)
double *albedo_array = NULL;

// Array of the radii of objects, in metres
double *phy_size_array = NULL;

// Calculator used to convert TT into UT, when calculating sidereal times for topocentric correction. This is only
// initialised if topocentric correction is requested.
static DeltaTCalculator topocentric_dt_calc;
static int topocentric_dt_calc_initialised = 0;

//! magnitudeEstimate_init - Initialise tables of data we use to estimate the magnitudes of objects

void magnitudeEstimate_init() {
    int i;

    // Allocate an array to store the sizes and albedos of the planets
    albedo_array = (double *) malloc(MAX_BODYID * sizeof(double));
    phy_size_array = (double *) malloc(MAX_BODYID * sizeof(double));
    if ((albedo_array == NULL) || (phy_size_array == NULL)) {
        ephem_fatal(__FILE__, __LINE__, "Malloc fail.");
        exit(1);
    }
    for (i = 0; i < MAX_BODYID; i++) albedo_array[i] = 0.0;
    for (i = 0; i < MAX_BODYID; i++) phy_size_array[i] = 0.0;

    // The sizes and albedos of the planets; data from various sources

    // Mercury
    phy_size_array[0] = 2.4397e6;
    albedo_array[0] = 0.138;

    // Venus
    phy_size_array[1] = 6.0518e6;
    albedo_array[1] = 0.67;

    // Earth
    phy_size_array[2] = phy_size_array[19] = 6.3710e6;
    albedo_array[2] = albedo_array[19] = 0.367;

    // Mars
    phy_size_array[3] = 3.3962e6;
    albedo_array[3] = 0.15;

    // Jupiter
    phy_size_array[4] = 6.9911e7;
    albedo_array[4] = 0.52;

    // Saturn
    phy_size_array[5] = 6.0268e7;
    albedo_array[5] = 0.47;

    // Uranus
    phy_size_array[6] = 2.5559e7;
    albedo_array[6] = 0.51;

    // Neptune
    phy_size_array[7] = 2.4764e7;
    albedo_array[7] = 0.41;

    // Pluto
    phy_size_array[8] = 1.1570e6;
    albedo_array[8] = (0.49 + 0.66) / 2.;

    // Moon
    phy_size_array[9] = 1.7374e6;
    albedo_array[9] = 0.113;

    // Sun
    phy_size_array[10] = 1.392e9 / 2;
    albedo_array[10] = 1;
}

//! magnitudeEstimate_shutdown - Free malloced memory within this module

void magnitudeEstimate_shutdown() {
    if (albedo_array != NULL) free(albedo_array);
    if (phy_size_array != NULL) free(phy_size_array);
    if (topocentric_dt_calc_initialised) delta_t_free(&topocentric_dt_calc);
    albedo_array = NULL;
    phy_size_array = NULL;
    topocentric_dt_calc_initialised = 0;
}

//! topocentric_sidereal_time - Calculate the Greenwich sidereal time used to apply topocentric correction. Sidereal
//! time measures the rotation of the Earth, and so it must be calculated from UT, not TT.
//! \param [in] jd_tt - Julian date (TT)
//! \return - Greenwich sidereal time (degrees)

static double topocentric_sidereal_time(const double jd_tt) {
#pragma omp critical (MagnitudeEstimate_delta_t_init)
    {
        // Make sure that the table of values of Delta T has been loaded
        if (!topocentric_dt_calc_initialised) {
            if (!delta_t_init(&topocentric_dt_calc)) {
                ephem_fatal(__FILE__, __LINE__, "Failed to initialise <DeltaTCalculator>.");
                exit(1);
            }
            topocentric_dt_calc_initialised = 1;
        }
    }

    return sidereal_time_jd(&topocentric_dt_calc, jd_tt) * 180 / M_PI;
}

//! correct_for_aberration - Correct the position of an object for the aberration of light which results from the Earth's
//! motion. This rotates the vector from the Earth to the object by up to ~20 arcseconds, without changing its length.
//! See equation (7.118) of the Explanatory Supplement.
//! \param [in] pos_true - The position of the object, already corrected for light travel time (AU)
//! \param [in] pos_earth - The position of the Earth (AU)
//! \param [in] earth_velocity - The Earth's velocity, as a fraction of the speed of light
//! \param [out] pos_apparent - The apparent position of the object (AU)

void correct_for_aberration(const double *pos_true, const double *pos_earth, const double *earth_velocity,
                            double *pos_apparent) {
    const double *V = earth_velocity;
    const double u1[3] = {
            pos_true[0] - pos_earth[0],
            pos_true[1] - pos_earth[1],
            pos_true[2] - pos_earth[2]
    };
    const double u1_mag = gsl_hypot3(u1[0], u1[1], u1[2]);
    const double u[3] = {u1[0] / u1_mag, u1[1] / u1_mag, u1[2] / u1_mag};
    const double V_mag = gsl_hypot3(V[0], V[1], V[2]);
    const double beta = sqrt(1 - gsl_pow_2(V_mag));
    const double f1 = u[0] * V[0] + u[1] * V[1] + u[2] * V[2];
    const double f2 = 1 + f1 / (1 + beta);

    for (int i = 0; i < 3; i++) {
        pos_apparent[i] = pos_earth[i] + (beta * u1[i] + f2 * u1_mag * V[i]) / (1 + f1);
    }
}

//! magnitudeEstimate - Estimate the brightness of an object, and calculate other quantities such as its RA and Dec.
//!
//! The object's distance from the Sun, and its phase, are calculated from the true positions of the object and the Sun.
//! The object's position in the sky, and its angular distance from the Sun, are calculated from apparent positions,
//! which are corrected for aberration.
//!
//! \param [in] body_id - Id number of body to have ephemeris computed. 0=Mercury. 2=Earth/Moon barycentre. 9=Pluto.
//! 10=Sun. 19=Geocentre. 1e7+n=Asteroid n. 2e7+n=Comet n.
//! \param [in] pos_object - x,y,z position of body, in ICRF v2, in AU, relative to solar system barycentre. Corrected
//! for light travel time, but not aberration. Negative x points to vernal equinox. z points to celestial north pole
//! (of J2000.0).
//! \param [in] pos_object_apparent - x,y,z position of body, also corrected for aberration.
//! \param [in] pos_earth - x,y,z position of Earth, in ICRF v2, in AU, relative to solar system barycentre.
//! \param [in] pos_sun - x,y,z position of Sun, corrected for light travel time, but not aberration.
//! \param [in] pos_sun_apparent - x,y,z position of Sun, also corrected for aberration.
//! \param [out] ra - Right ascension of the object (requested epoch; radians; geocentric or topocentric)
//! \param [out] dec - Declination of the object (requested epoch; radians; geocentric or topocentric)
//! \param [out] mag - Estimated V-band magnitude of the object
//! \param [out] phase - Phase of the object (0-1)
//! \param [out] angSize - Angular size of the object (diameter; arcseconds)
//! \param [out] phySize - Physical size of the object (diameter; metres)
//! \param [out] albedoOut - Albedo of the object (0-1)
//! \param [out] sunDist - Distance of the object from the Sun (AU)
//! \param [out] earthDist - Distance of the object from the Earth (AU)
//! \param [out] sunAngDist - Angular distance of the object from the Sun, as seen from the Earth (radians)
//! \param [out] theta_eso - Angular distance of the object from the Earth, as seen from the Sun (radians)
//! \param [out] eclipticLongitude - The ecliptic longitude of the object (radians)
//! \param [out] eclipticLatitude - The ecliptic latitude of the object (radians)
//! \param [out] eclipticDistance - The separation of the object from the Sun, in ecliptic longitude (radians)
//! \param [in] ra_dec_epoch - The epoch of the RA/Dec coordinates to output. Supply 2451545.0 for J2000.0.
//! \param [in] julian_date - The epoch of this data point, used to calculate the required topocentric correction (TT).
//! \param [in] do_topocentric_correction - Boolean indicating whether to apply topocentric correction to (ra, dec)
//! \param [in] topocentric_latitude - Latitude (deg) of observer on Earth, if topocentric correction is applied.
//! \param [in] topocentric_longitude - Longitude (deg) of observer on Earth, if topocentric correction is applied.

void magnitudeEstimate(const int body_id,
                       const double *pos_object, const double *pos_object_apparent,
                       const double *pos_earth, const double *pos_sun, const double *pos_sun_apparent,
                       double *ra, double *dec, double *mag, double *phase, double *angSize,
                       double *phySize, double *albedoOut, double *sunDist, double *earthDist, double *sunAngDist,
                       double *theta_eso, double *eclipticLongitude, double *eclipticLatitude,
                       double *eclipticDistance, const double ra_dec_epoch, const double julian_date,
                       const int do_topocentric_correction,
                       const double topocentric_latitude, const double topocentric_longitude) {

    // True position of the object
    const double xo = pos_object[0], yo = pos_object[1], zo = pos_object[2];

    // Apparent position of the object
    const double xo_app = pos_object_apparent[0], yo_app = pos_object_apparent[1], zo_app = pos_object_apparent[2];

    // Position of the Earth
    const double xe = pos_earth[0], ye = pos_earth[1], ze = pos_earth[2];

    // True position of the Sun
    const double xs = pos_sun[0], ys = pos_sun[1], zs = pos_sun[2];

    // Apparent position of the Sun
    const double xs_app = pos_sun_apparent[0], ys_app = pos_sun_apparent[1], zs_app = pos_sun_apparent[2];

    // If requested, then apply topocentric correction to (xe, ye, ze), moving our frame of reference from the centre
    // of the Earth to a point on the surface
    double topocentric_offset[3] = {0, 0, 0};
    if (do_topocentric_correction) {
        const double st = topocentric_sidereal_time(julian_date); // degrees
        const double origin[3] = {0, 0, 0};
        earthTopocentricPositionICRF(topocentric_offset, topocentric_latitude, topocentric_longitude,
                                     1, origin, julian_date, st);
    }

    const double xe_topocentric = xe + topocentric_offset[0];
    const double ye_topocentric = ye + topocentric_offset[1];
    const double ze_topocentric = ze + topocentric_offset[2];

    // Distance of object from Sun
    const double Dso = sqrt(gsl_pow_2(xs - xo) + gsl_pow_2(ys - yo) + gsl_pow_2(zs - zo));

    // Distance of object from Earth
    const double Deo = sqrt(
            gsl_pow_2(xe_topocentric - xo) +
            gsl_pow_2(ye_topocentric - yo) +
            gsl_pow_2(ze_topocentric - zo));

    // Angle <Earth - Object - Sun>
    const double theta = angDist_ABC(xe_topocentric, ye_topocentric, ze_topocentric,
                                     xo, yo, zo,
                                     xs, ys, zs);
    const double theta_deg = theta * 180 / M_PI;

    double albedo, Ro;

    // The phase of the object, in range 0 to 1
    *phase = (1 + cos(theta)) / 2;

    // For comets, we always assume full phase when calculating magnitudes
    if (body_id >= COMETS_OFFSET) *phase = 1;

    // Body is a planet, the Moon or Sun
    if (body_id < MAX_BODYID) {
#pragma omp critical (MagnitudeEstimate_init)
        {
            // Make sure that the array of albedos and radii of solar system objects had been initialised
            if (albedo_array == NULL) magnitudeEstimate_init();
        }

        // Look up the albedo of this object, and its radius in AU
        albedo = albedo_array[body_id];
        Ro = phy_size_array[body_id] / GSL_CONST_MKSA_ASTRONOMICAL_UNIT; // Radius of object in AU

        if (body_id == 0) {
            // Empirical formula for the magnitude of Mercury
            // http://adsabs.harvard.edu/abs/2005AJ....129.2902H
            // http://aa.usno.navy.mil/publications/reports/Hilton2005a.pdf
            *mag = 5 * log10(Dso * Deo) - 0.60 + 4.98 * (theta_deg / 100) - 4.88 * gsl_pow_2(theta_deg / 100) +
                   3.02 * gsl_pow_3(theta_deg / 100);
        } else if (body_id == 1) {
            // Empirical formula for the magnitude of Venus
            // http://adsabs.harvard.edu/abs/2005AJ....129.2902H
            // http://aa.usno.navy.mil/publications/reports/Hilton2005a.pdf
            *mag = 5 * log10(Dso * Deo) - 4.4 + 0.09 * (theta_deg / 100) + 2.39 * gsl_pow_2(theta_deg / 100) -
                   0.65 * gsl_pow_3(theta_deg / 100);
        } else if (body_id == 3) {
            // Empirical formula for the magnitude of Mars
            // See page 285 of Jean Meeus, Astronomical Algorithms
            *mag = -1.52 + 5 * log10(Dso * Deo) + 0.016 * theta_deg;
        } else if (body_id == 5) {
            // Empirical formula for the magnitude of Saturn
            // This is a special case because of its ring
            *mag = -8.88 + 5 * log10(Dso * Deo);
            const double satpole[3] = {0.0856252844139301, 0.0733006357177292, 0.9936273584560815};
            //const double sunDot = (xo-xs)*satpole[0] + (yo-ys)*satpole[1] + (zo-zs)*satpole[2];
            const double dist = sqrt(gsl_pow_2(xo - xe) + gsl_pow_2(yo - ye) + gsl_pow_2(zo - ze));
            const double earthDot = (xo - xe) * satpole[0] + (yo - ye) * satpole[1] + (zo - ze) * satpole[2];
            const double B = fabs(M_PI / 2 - acos(earthDot / dist));
            const double delta_u = theta_deg;
            *mag += 0.044 * fabs(delta_u) - 2.60 * sin(B) + 1.25 * gsl_pow_2(sin(B)); // Meeus pp 285
        } else {
            // For all other objects, we use the absolute magnitude of Sun (4.83) plus distance modulus
            *mag = 4.83 + 5 * log10(Dso * Deo / Ro / sqrt(albedo) / sqrt(*phase) / 2062650.);
        }
    } else if (body_id >= ASTEROIDS_OFFSET) {
        // Routine for estimating the magnitudes of asteroids and comets
        orbitalElements orbital_elements_0 = orbitalElements_nullOrbitalElements();
        orbitalElements orbital_elements_1 = orbitalElements_nullOrbitalElements();
        double weight_0 = 0;
        double weight_1 = 0;
        int fail = 0;
        albedo = GSL_NAN;
        Ro = GSL_NAN;

        if (body_id < COMETS_OFFSET) {
            // Fetch asteroid record
            const int object_index = body_id - ASTEROIDS_OFFSET;
            const int item_count = orbitalElements_fetch(
                    1, object_index, julian_date,
                    &orbital_elements_0, &weight_0, &orbital_elements_1, &weight_1);
            if (item_count < 1) fail = 1;
        } else {
            // Fetch comet record
            const int object_index = body_id - COMETS_OFFSET;
            const int item_count = orbitalElements_fetch(
                    2, object_index, julian_date,
                    &orbital_elements_0, &weight_0, &orbital_elements_1, &weight_1);
            if (item_count < 1) fail = 1;
        }

        // Use the set of orbital elements with the greatest weight.
        const orbitalElements *best_elements = (weight_0 >= weight_1) ? (&orbital_elements_0) : (&orbital_elements_1);

        if (!fail) {
            // Absolute magnitude of asteroid is expressed at 1 AU
            *mag = best_elements->absoluteMag + 5 * log10(Deo) +
                   2.5 * best_elements->slopeParam_n * log10(Dso);

            if (best_elements->slopeParam_G > -100) {
                const double G = best_elements->slopeParam_G; // See page 231 of Meeus
                const double phi_1 = exp(-3.33 * pow(tan(theta / 2), 0.63));
                const double phi_2 = exp(-1.87 * pow(tan(theta / 2), 1.22));
                *mag -= 2.5 * log10((1 - G) * phi_1 + G * phi_2);
            } else {
                *mag -= 2.5 * log10(*phase); // Apply geometric phase correction
            }
        } else {
            // Comet or asteroid has an illegal body_id
            albedo = Ro = *mag = GSL_NAN;
        }
    } else {
        // For other bodies, we don't know how to calculate a magnitude
        albedo = Ro = *mag = GSL_NAN;
    }


    // Populate the angular diameter, physical size, etc, of this object
    *angSize = 2 * atan(Ro / Deo) / M_PI * 180 * 3600; // angular diameter, in arcseconds
    *phySize = 2 * (Ro * GSL_CONST_MKSA_ASTRONOMICAL_UNIT); // diameter, metres
    *albedoOut = albedo;
    *sunDist = Dso;
    *earthDist = Deo;

    // Angle <Object - Earth - Sun>
    *sunAngDist = angDist_ABC(xo_app, yo_app, zo_app,
                              xe_topocentric, ye_topocentric, ze_topocentric,
                              xs_app, ys_app, zs_app);

    // Angle <Earth - Sun - Object>
    *theta_eso = angDist_ABC(xe_topocentric, ye_topocentric, ze_topocentric,
                             xs, ys, zs,
                             xo, yo, zo);

    // The Sun is a special case...
    if (body_id == 10) {
        *phase = 1;
        *sunAngDist = 0;
        *theta_eso = 0;
        *mag = 4.83 + 5 * log10(Deo / 2062650.);
    }

    // The Earth is also a special case...
    if ((body_id == 2) || (body_id == 19)) {
        *phase = 1;
        *angSize = 180 * 3600;
        *mag = GSL_NAN;
    }

    // Compute RA and Dec from J2000.0 coordinates
    {
        // Position of object relative to the geocentre, in J2000.0 coordinates
        const double x2 = xo_app - xe_topocentric;
        const double y2 = yo_app - ye_topocentric;
        const double z2 = zo_app - ze_topocentric;
        *ra = atan2(y2, x2);
        *dec = asin(z2 / sqrt(gsl_pow_2(x2) + gsl_pow_2(y2) + gsl_pow_2(z2)));
        // Clamp RA within range 0 to 2pi radians
        if (*ra < 0) *ra += 2 * M_PI;
    }

    // Compute ecliptic distance from J2000.0 coordinates
    {
        // Position of object relative to the geocentre
        const double xo2 = xo_app - xe_topocentric;
        const double yo2 = yo_app - ye_topocentric;
        const double zo2 = zo_app - ze_topocentric;

        // Position of Sun relative to the geocentre
        const double xs2 = xs_app - xe_topocentric;
        const double ys2 = ys_app - ye_topocentric;
        const double zs2 = zs_app - ze_topocentric;

        const double epsilon = (23. + 26. / 60. + 21.448 / 3600.) / 180. * M_PI; // Meeus (22.2)
        // negative x-axis points to the vernal equinox;
        // (y,z) get tipped up by 23.5 degrees from (RA,Dec) to equatorial coordinates
        const double xo3 = xo2;
        const double yo3 = cos(epsilon) * yo2 + sin(epsilon) * zo2;
        const double zo3 = -sin(epsilon) * yo2 + cos(epsilon) * zo2;

        // negative x-axis points to the vernal equinox;
        // (y,z) get tipped up by 23.5 degrees from (RA,Dec) to equatorial coordinates
        const double xs3 = xs2;
        const double ys3 = cos(epsilon) * ys2 + sin(epsilon) * zs2;
        //const double zs3     = -sin(epsilon)*ys2 + cos(epsilon)*zs2;

        *eclipticLongitude = atan2(yo3, xo3);
        *eclipticLatitude = asin(zo3 / sqrt(gsl_pow_2(xo3) + gsl_pow_2(yo3) + gsl_pow_2(zo3)));
        *eclipticDistance = atan2(yo3, xo3) - atan2(ys3, xs3);

        // Make sure that distance between Sun and object along the ecliptic is in the range +/- pi
        while (*eclipticDistance < -M_PI) *eclipticDistance += 2 * M_PI;
        while (*eclipticDistance > M_PI) *eclipticDistance -= 2 * M_PI;

        if (*eclipticDistance < 0) (*theta_eso) *= -1;
    }

    // Convert RA and Dec to requested epoch
    if (ra_dec_epoch != 2451545.0) {
        const double ra_j2000 = *ra;  // radians
        const double dec_j2000 = *dec;  // radians
        double ra_epoch, dec_epoch;
        ra_dec_from_j2000(ra_j2000, dec_j2000, ra_dec_epoch, &ra_epoch, &dec_epoch);
        *ra = ra_epoch;  // radians
        *dec = dec_epoch;  // radians
    }
}

/**
 * Physical constants
 */

#define AU            149597871e3 /* metres */

// Values taken from WGS84
// https://en.wikipedia.org/wiki/World_Geodetic_System
#define RADIUS_EARTH_EQUATOR 6378137. /* metres */
#define RADIUS_EARTH_POLE    6356752.314245 /* metres */

//! earthTopocentricPositionICRF - Return the 3D position of a point on the Earth's surface, in ICRF coordinates,
//! relative to the solar system barycentre (the origin and coordinate system used by DE4xx).
//! @param [out] out - A three-component Cartesian vector.
//! @param [in] lat - Latitude, degrees
//! @param [in] lng - Longitude, degrees
//! @param [in] radius_in_earth_radii - The radial position, in Earth radii, of the location to query. Set to 1 for
//! Earth's surface.
//! @param [in] pos_earth - The 3D position of the centre of the Earth at the epoch, as quoted by DE4xx
//! @param [in] epoch - The Julian Day number when the calculation is to be performed
//! @param [in] sidereal_time - Sidereal time in degrees

void earthTopocentricPositionICRF(double *out, const double lat, const double lng, const double radius_in_earth_radii,
                                  const double *pos_earth, const double epoch, const double sidereal_time) {

    // In radians, the geodetic coordinates of the requested point, rotated to place RA=0 at longitude 0
    const double lat_geodetic = lat * M_PI / 180;
    const double lng_geodetic = (lng + sidereal_time) * M_PI / 180;

    // Position in WGS84 coordinate system
    // See <https://en.wikipedia.org/wiki/Reference_ellipsoid>
    const double altitude = 0;  // metres

    const double n = gsl_pow_2(RADIUS_EARTH_EQUATOR) / sqrt(gsl_pow_2(RADIUS_EARTH_EQUATOR * cos(lat_geodetic)) +
                                                            gsl_pow_2(RADIUS_EARTH_POLE * sin(lat_geodetic)));
    const double x = (n + altitude) * cos(lng_geodetic) * cos(lat_geodetic);
    const double y = (n + altitude) * sin(lng_geodetic) * cos(lat_geodetic);
    const double z = (gsl_pow_2(RADIUS_EARTH_POLE / RADIUS_EARTH_EQUATOR) * n + altitude) * sin(lat_geodetic);

    // Work out RA and Dec of star above this point, for ecliptic of epoch
    const double radius_geoid = sqrt(gsl_pow_2(x) + gsl_pow_2(y) + gsl_pow_2(z));  // metres

    const double lat_at_epoch = asin(z / radius_geoid);  // planetocentric coordinates; radians
    const double lng_at_epoch = atan2(y, x);  // planetocentric coordinates; radians

    // Transform into J2000.0
    double lat_j2000, lng_j2000; // radians
    ra_dec_to_j2000(lng_at_epoch, lat_at_epoch, epoch, &lng_j2000, &lat_j2000);

    // Output position relative to the solar system barycentre, in ICRF coordinates
    const double radius_requested = radius_geoid * radius_in_earth_radii / AU;  // AU
    out[0] = cos(lat_j2000) * cos(lng_j2000) * radius_requested + pos_earth[0];
    out[1] = cos(lat_j2000) * sin(lng_j2000) * radius_requested + pos_earth[1];
    out[2] = sin(lat_j2000) * radius_requested + pos_earth[2];
}