// meeus.c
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

// This file implements the approximate algorithms for the positions of the Sun, Moon and planets which are presented
// in Jean Meeus's Astronomical Algorithms (2nd edition, 1998; Willmann-Bell). All chapter, page and equation numbers
// quoted below refer to that edition.
//
//   Object           | Chapter                                   | Theory
//   -----------------+-------------------------------------------+----------------------------------------------
//   Mercury-Neptune  | 32 - Positions of the Planets (page 217)  | VSOP87, shortened as in Appendix III (page 413)
//   Sun              | 25 - Solar Coordinates (page 163)         | VSOP87 position of the Earth, reversed
//   Moon             | 47 - Position of the Moon (page 337)      | ELP-2000/82, shortened
//   Pluto            | 37 - Pluto (page 263)                     | Fit to numerical integration, AD 1885-2099 only
//
// Accuracy
// --------
//
// Meeus quotes the following accuracies. For VSOP87, he gives a formula for estimating the error which results from
// shortening the series (page 220); these errors are typically no more than an arcsecond or two. For the Moon, the
// error is approximately 10 arcsec in longitude and 4 arcsec in latitude (page 337). For Pluto, the error is up to
// 0.07 arcsec in longitude and 0.02 arcsec in latitude, relative to the numerical integration it was fitted to
// (page 263).
//
// The accuracy of this implementation has been measured by comparing its output with DE441. The table shows the largest
// difference in the geocentric J2000.0 position of each object, in arcseconds, at 2500 epochs in each time period:
//
//   Object  | 1900 to | 1600 to |    0 to | 2400 to | -2000 to | 4000 to | -3900 to | 6000 to
//           |    2100 |    2400 |    1600 |    4000 |        0 |    6000 |    -2000 |    7900
//   --------+---------+---------+---------+---------+----------+---------+----------+--------
//   Sun     |     0.7 |     0.7 |     3.9 |     3.6 |       62 |      58 |      283 |     283
//   Moon    |    12.5 |    12.5 |      56 |      21 |      279 |     206 |      715 |     791
//   Mercury |     1.0 |     0.9 |     4.2 |     4.3 |       64 |      61 |      288 |     285
//   Venus   |     1.9 |     1.9 |     5.8 |     4.5 |       61 |      57 |      297 |     292
//   Mars    |     2.6 |     4.0 |     8.4 |    17.7 |       60 |      88 |      298 |     322
//   Jupiter |     0.9 |     1.4 |     7.5 |     3.3 |      122 |      88 |      684 |     552
//   Saturn  |     1.1 |     1.5 |     9.0 |    11.3 |      132 |     133 |     1382 |     922
//   Uranus  |     2.1 |     5.0 |      44 |      26 |       46 |      96 |      272 |     306
//   Neptune |     2.6 |     6.8 |      42 |      21 |      130 |      24 |      405 |     215
//
// Pluto agrees with DE441 to 3.2 arcsec throughout the period 1885-2099, which is the only period when it can be used.
//
// Between 1900 and 2100, distances from the Earth agree with DE441 to 1 part in 100,000 for the Sun and planets, and
// 1.2 parts in 10,000 (45 km) for the Moon.
//
// These errors grow rapidly more than ~2000 years from J2000.0. This is partly because the expressions for precession
// in Chapter 21 become inaccurate, which displaces all objects by ~1 arcmin in 2000 BC, and ~5 arcmin in 4000 BC. We
// need these to convert positions from the equinox of date to J2000.0.
//
// All positions are set to NaN more than 6000 years from J2000.0, and for Pluto outside the period 1885-2099.

#include <stdlib.h>
#include <stdio.h>
#include <math.h>

#include <gsl/gsl_math.h>
#include <gsl/gsl_const_mksa.h>

#include "mathsTools/precession.h"

#include "magnitudeEstimate.h"
#include "meeus.h"
#include "meeus_vsop87.h"
#include "orbitalElements.h"

// The Julian day number of the epoch J2000.0
#define JD_J2000 2451545.0

// The obliquity of the ecliptic at J2000.0 (degrees); equation (22.2); page 147
#define OBLIQUITY_J2000 (23. + 26. / 60. + 21.448 / 3600.)

// Conversion factors into radians
#define DEGREE (M_PI / 180)
#define ARCSECOND (M_PI / 180 / 3600)

// The range of Julian day numbers for which we use the expressions for Pluto in Chapter 37. Meeus states that they are
// not valid outside the period AD 1885-2099 (page 263).
#define PLUTO_JD_MIN 2409542.5 // 1885 Jan 1
#define PLUTO_JD_MAX 2488069.5 // 2100 Jan 1

// The range of Julian day numbers for which we use all other algorithms: 6000 years either side of J2000.0. Outside
// this range, the polynomial expressions they contain rapidly diverge.
#define MEEUS_JD_MIN (JD_J2000 - 6000 * 365.25)
#define MEEUS_JD_MAX (JD_J2000 + 6000 * 365.25)

//! vsop87_sum - Evaluate the VSOP87 series for one coordinate of a planet; Chapter 32, page 218.
//! \param [in] series - The list of <VSOP87_POWERS> series, each of which is multiplied by a power of <tau>
//! \param [in] tau - Time since J2000.0 (Julian millennia; TT); equation (32.1)
//! \return - The value of the coordinate (radians or AU)

static double vsop87_sum(const vsop87_series *series, const double tau) {
    double output = 0;

    // Use Horner's method to sum the powers of <tau>
    for (int power = VSOP87_POWERS - 1; power >= 0; power--) {
        // Sum the smallest terms first, to minimise rounding errors
        double sum = 0;
        for (int i = series[power].term_count - 1; i >= 0; i--) {
            const vsop87_term *term = &series[power].terms[i];
            sum += term->A * cos(term->B + term->C * tau);
        }
        output = output * tau + sum;
    }

    return output * 1e-8;
}

//! meeus_planet_heliocentric - Calculate the geometric heliocentric position of one of the planets Mercury to Neptune,
//! using the planetary theory VSOP87. See Chapter 32, pages 217-219. The coefficients are in <meeus_vsop87.h>, and
//! correspond to Meeus's Appendix III (page 413 onwards).
//! \param [in] body_id - The planet to query: 0=Mercury, 1=Venus, 2=Earth (its centre; not the Earth-Moon barycentre),
//! 3=Mars ... 7=Neptune
//! \param [in] jd - Julian date (TT)
//! \param [out] lng - Heliocentric ecliptic longitude (radians; mean dynamical ecliptic and equinox of date; 0 to 2pi)
//! \param [out] lat - Heliocentric ecliptic latitude (radians; mean dynamical ecliptic and equinox of date)
//! \param [out] radius - Distance from the Sun (AU)

void meeus_planet_heliocentric(const int body_id, const double jd, double *lng, double *lat, double *radius) {
    // Return NaN if this object is not included in VSOP87
    if ((body_id < 0) || (body_id > 7)) {
        *lng = *lat = *radius = GSL_NAN;
        return;
    }

    // Equation (32.1), page 218
    const double tau = (jd - JD_J2000) / 365250;

    *lng = fmod(vsop87_sum(vsop87_planets[body_id].L, tau), 2 * M_PI);
    *lat = vsop87_sum(vsop87_planets[body_id].B, tau);
    *radius = vsop87_sum(vsop87_planets[body_id].R, tau);
    if (*lng < 0) *lng += 2 * M_PI;
}

//! meeus_vsop87_to_fk5 - Convert ecliptic coordinates from the dynamical reference frame of VSOP87 into the FK5
//! system. This is a shift of less than 0.1 arcseconds. See Chapter 32, equation (32.3), page 219.
//! \param [in] jd - Julian date (TT)
//! \param [in,out] lng - Ecliptic longitude (radians; ecliptic and equinox of date)
//! \param [in,out] lat - Ecliptic latitude (radians; ecliptic and equinox of date)

void meeus_vsop87_to_fk5(const double jd, double *lng, double *lat) {
    const double T = (jd - JD_J2000) / 36525; // Julian centuries
    const double L_prime = *lng - (1.397 * T + 0.00031 * T * T) * DEGREE;
    const double delta_lng = -0.09033 + 0.03916 * (cos(L_prime) + sin(L_prime)) * tan(*lat);
    const double delta_lat = 0.03916 * (cos(L_prime) - sin(L_prime));

    *lng += delta_lng * ARCSECOND;
    *lat += delta_lat * ARCSECOND;
}

// Table 37.A; page 265 onwards. Periodic terms for the heliocentric position of Pluto.
// The columns are:
//   0-2: Multiples of J, S, P in the argument
//   3-4: Longitude; coefficients of the sine and cosine of the argument (1e-6 degrees)
//   5-6: Latitude; coefficients of the sine and cosine of the argument (1e-6 degrees)
//   7-8: Radius vector; coefficients of the sine and cosine of the argument (1e-7 AU)
static const int pluto_terms[43][9] = {
    {0, 0, 1, -19799805, 19850055, -5452852, -14974862, 66865439, 68951812},
    {0, 0, 2, 897144, -4954829, 3527812, 1672790, -11827535, -332538},
    {0, 0, 3, 611149, 1211027, -1050748, 327647, 1593179, -1438890},
    {0, 0, 4, -341243, -189585, 178690, -292153, -18444, 483220},
    {0, 0, 5, 129287, -34992, 18650, 100340, -65977, -85431},
    {0, 0, 6, -38164, 30893, -30697, -25823, 31174, -6032},
    {0, 1, -1, 20442, -9987, 4878, 11248, -5794, 22161},
    {0, 1, 0, -4063, -5071, 226, -64, 4601, 4032},
    {0, 1, 1, -6016, -3336, 2030, -836, -1729, 234},
    {0, 1, 2, -3956, 3039, 69, -604, -415, 702},
    {0, 1, 3, -667, 3572, -247, -567, 239, 723},
    {0, 2, -2, 1276, 501, -57, 1, 67, -67},
    {0, 2, -1, 1152, -917, -122, 175, 1034, -451},
    {0, 2, 0, 630, -1277, -49, -164, -129, 504},
    {1, -1, 0, 2571, -459, -197, 199, 480, -231},
    {1, -1, 1, 899, -1449, -25, 217, 2, -441},
    {1, 0, -3, -1016, 1043, 589, -248, -3359, 265},
    {1, 0, -2, -2343, -1012, -269, 711, 7856, -7832},
    {1, 0, -1, 7042, 788, 185, 193, 36, 45763},
    {1, 0, 0, 1199, -338, 315, 807, 8663, 8547},
    {1, 0, 1, 418, -67, -130, -43, -809, -769},
    {1, 0, 2, 120, -274, 5, 3, 263, -144},
    {1, 0, 3, -60, -159, 2, 17, -126, 32},
    {1, 0, 4, -82, -29, 2, 5, -35, -16},
    {1, 1, -3, -36, -29, 2, 3, -19, -4},
    {1, 1, -2, -40, 7, 3, 1, -15, 8},
    {1, 1, -1, -14, 22, 2, -1, -4, 12},
    {1, 1, 0, 4, 13, 1, -1, 5, 6},
    {1, 1, 1, 5, 2, 0, -1, 3, 1},
    {1, 1, 3, -1, 0, 0, 0, 6, -2},
    {2, 0, -6, 2, 0, 0, -2, 2, 2},
    {2, 0, -5, -4, 5, 2, 2, -2, -2},
    {2, 0, -4, 4, -7, -7, 0, 14, 13},
    {2, 0, -3, 14, 24, 10, -8, -63, 13},
    {2, 0, -2, -49, -34, -3, 20, 136, -236},
    {2, 0, -1, 163, -48, 6, 5, 273, 1065},
    {2, 0, 0, 9, -24, 14, 17, 251, 149},
    {2, 0, 1, -4, 1, -2, 0, -25, -9},
    {2, 0, 2, -3, 1, 0, 0, 9, -2},
    {2, 0, 3, 1, 3, 0, 0, -8, 7},
    {3, 0, -2, -3, -1, 0, 1, 2, -10},
    {3, 0, -1, 5, -3, 0, 0, 19, 35},
    {3, 0, 0, 0, 0, 1, 0, 10, 3}
};

//! meeus_pluto_heliocentric - Calculate the geometric heliocentric position of Pluto. See Chapter 37, pages 263-268.
//! Meeus states that these expressions are not valid outside the period AD 1885-2099. Within it, he quotes maximum
//! errors relative to the numerical integration they were fitted to of 0.07 arcsec in longitude; 0.02 arcsec in
//! latitude; and 0.000006 AU in radius vector.
//! \param [in] jd - Julian date (TT)
//! \param [out] lng - Heliocentric ecliptic longitude (radians; ecliptic and equinox of J2000.0; NOT of date)
//! \param [out] lat - Heliocentric ecliptic latitude (radians; ecliptic and equinox of J2000.0; NOT of date)
//! \param [out] radius - Distance from the Sun (AU)

void meeus_pluto_heliocentric(const double jd, double *lng, double *lat, double *radius) {
    const double T = (jd - JD_J2000) / 36525; // Julian centuries

    // Mean longitudes of Jupiter, Saturn and Pluto (radians); page 263
    const double J = (34.35 + 3034.9057 * T) * DEGREE;
    const double S = (50.08 + 1222.1138 * T) * DEGREE;
    const double P = (238.96 + 144.9600 * T) * DEGREE;

    // Sum the smallest terms first, to minimise rounding errors
    double sum_lng = 0, sum_lat = 0, sum_radius = 0;
    for (int i = (int) (sizeof(pluto_terms) / sizeof(pluto_terms[0])) - 1; i >= 0; i--) {
        const int *t = pluto_terms[i];
        const double alpha = t[0] * J + t[1] * S + t[2] * P;
        const double s = sin(alpha);
        const double c = cos(alpha);
        sum_lng += t[3] * s + t[4] * c;
        sum_lat += t[5] * s + t[6] * c;
        sum_radius += t[7] * s + t[8] * c;
    }

    // Constants and secular terms; page 264
    *lng = fmod((238.958116 + 144.96 * T + sum_lng * 1e-6) * DEGREE, 2 * M_PI);
    *lat = (-3.908239 + sum_lat * 1e-6) * DEGREE;
    *radius = 40.7241346 + sum_radius * 1e-7;
    if (*lng < 0) *lng += 2 * M_PI;
}

// Table 47.A; pages 339-340. Periodic terms for the longitude and distance of the Moon.
// The columns are:
//   0-3: Multiples of D, M, M', F in the argument
//   4: Longitude; coefficient of the sine of the argument (1e-6 degrees)
//   5: Distance; coefficient of the cosine of the argument (metres)
static const int moon_terms_lng_dist[60][6] = {
    {0, 0, 1, 0, 6288774, -20905355},
    {2, 0, -1, 0, 1274027, -3699111},
    {2, 0, 0, 0, 658314, -2955968},
    {0, 0, 2, 0, 213618, -569925},
    {0, 1, 0, 0, -185116, 48888},
    {0, 0, 0, 2, -114332, -3149},
    {2, 0, -2, 0, 58793, 246158},
    {2, -1, -1, 0, 57066, -152138},
    {2, 0, 1, 0, 53322, -170733},
    {2, -1, 0, 0, 45758, -204586},
    {0, 1, -1, 0, -40923, -129620},
    {1, 0, 0, 0, -34720, 108743},
    {0, 1, 1, 0, -30383, 104755},
    {2, 0, 0, -2, 15327, 10321},
    {0, 0, 1, 2, -12528, 0},
    {0, 0, 1, -2, 10980, 79661},
    {4, 0, -1, 0, 10675, -34782},
    {0, 0, 3, 0, 10034, -23210},
    {4, 0, -2, 0, 8548, -21636},
    {2, 1, -1, 0, -7888, 24208},
    {2, 1, 0, 0, -6766, 30824},
    {1, 0, -1, 0, -5163, -8379},
    {1, 1, 0, 0, 4987, -16675},
    {2, -1, 1, 0, 4036, -12831},
    {2, 0, 2, 0, 3994, -10445},
    {4, 0, 0, 0, 3861, -11650},
    {2, 0, -3, 0, 3665, 14403},
    {0, 1, -2, 0, -2689, -7003},
    {2, 0, -1, 2, -2602, 0},
    {2, -1, -2, 0, 2390, 10056},
    {1, 0, 1, 0, -2348, 6322},
    {2, -2, 0, 0, 2236, -9884},
    {0, 1, 2, 0, -2120, 5751},
    {0, 2, 0, 0, -2069, 0},
    {2, -2, -1, 0, 2048, -4950},
    {2, 0, 1, -2, -1773, 4130},
    {2, 0, 0, 2, -1595, 0},
    {4, -1, -1, 0, 1215, -3958},
    {0, 0, 2, 2, -1110, 0},
    {3, 0, -1, 0, -892, 3258},
    {2, 1, 1, 0, -810, 2616},
    {4, -1, -2, 0, 759, -1897},
    {0, 2, -1, 0, -713, -2117},
    {2, 2, -1, 0, -700, 2354},
    {2, 1, -2, 0, 691, 0},
    {2, -1, 0, -2, 596, 0},
    {4, 0, 1, 0, 549, -1423},
    {0, 0, 4, 0, 537, -1117},
    {4, -1, 0, 0, 520, -1571},
    {1, 0, -2, 0, -487, -1739},
    {2, 1, 0, -2, -399, 0},
    {0, 0, 2, -2, -381, -4421},
    {1, 1, 1, 0, 351, 0},
    {3, 0, -2, 0, -340, 0},
    {4, 0, -3, 0, 330, 0},
    {2, -1, 2, 0, 327, 0},
    {0, 2, 1, 0, -323, 1165},
    {1, 1, -1, 0, 299, 0},
    {2, 0, 3, 0, 294, 0},
    {2, 0, -1, -2, 0, 8752}
};

// Table 47.B; page 341. Periodic terms for the latitude of the Moon.
// The columns are:
//   0-3: Multiples of D, M, M', F in the argument
//   4: Latitude; coefficient of the sine of the argument (1e-6 degrees)
static const int moon_terms_lat[60][5] = {
    {0, 0, 0, 1, 5128122},
    {0, 0, 1, 1, 280602},
    {0, 0, 1, -1, 277693},
    {2, 0, 0, -1, 173237},
    {2, 0, -1, 1, 55413},
    {2, 0, -1, -1, 46271},
    {2, 0, 0, 1, 32573},
    {0, 0, 2, 1, 17198},
    {2, 0, 1, -1, 9266},
    {0, 0, 2, -1, 8822},
    {2, -1, 0, -1, 8216},
    {2, 0, -2, -1, 4324},
    {2, 0, 1, 1, 4200},
    {2, 1, 0, -1, -3359},
    {2, -1, -1, 1, 2463},
    {2, -1, 0, 1, 2211},
    {2, -1, -1, -1, 2065},
    {0, 1, -1, -1, -1870},
    {4, 0, -1, -1, 1828},
    {0, 1, 0, 1, -1794},
    {0, 0, 0, 3, -1749},
    {0, 1, -1, 1, -1565},
    {1, 0, 0, 1, -1491},
    {0, 1, 1, 1, -1475},
    {0, 1, 1, -1, -1410},
    {0, 1, 0, -1, -1344},
    {1, 0, 0, -1, -1335},
    {0, 0, 3, 1, 1107},
    {4, 0, 0, -1, 1021},
    {4, 0, -1, 1, 833},
    {0, 0, 1, -3, 777},
    {4, 0, -2, 1, 671},
    {2, 0, 0, -3, 607},
    {2, 0, 2, -1, 596},
    {2, -1, 1, -1, 491},
    {2, 0, -2, 1, -451},
    {0, 0, 3, -1, 439},
    {2, 0, 2, 1, 422},
    {2, 0, -3, -1, 421},
    {2, 1, -1, 1, -366},
    {2, 1, 0, 1, -351},
    {4, 0, 0, 1, 331},
    {2, -1, 1, 1, 315},
    {2, -2, 0, -1, 302},
    {0, 0, 1, 3, -283},
    {2, 1, 1, -1, -229},
    {1, 1, 0, -1, 223},
    {1, 1, 0, 1, 223},
    {0, 1, -2, -1, -220},
    {2, 1, -1, -1, -220},
    {1, 0, 1, 1, -185},
    {2, -1, -2, -1, 181},
    {0, 1, 2, 1, -177},
    {4, 0, -2, -1, 176},
    {4, -1, -1, -1, 166},
    {1, 0, 1, -1, -164},
    {4, 0, 1, -1, 132},
    {1, 0, -1, -1, -119},
    {4, -1, 0, -1, 115},
    {2, -2, 0, 1, 107}
};

//! meeus_moon_geocentric - Calculate the geocentric position of the Moon. See Chapter 47, pages 337-342. This is a
//! shortened version of the lunar theory ELP-2000/82 by Chapront-Touze & Chapront. Meeus states that it is accurate to
//! approximately 10 arcsec in longitude, and 4 arcsec in latitude (page 337).
//!
//! The constant term of the Moon's mean longitude includes the effect of light travel time, and so this is the apparent
//! position of the Moon, except that nutation is not included. No correction for aberration should be applied.
//! \param [in] jd - Julian date (TT)
//! \param [out] lng - Geocentric ecliptic longitude (radians; mean ecliptic and equinox of date; 0 to 2pi)
//! \param [out] lat - Geocentric ecliptic latitude (radians; mean ecliptic and equinox of date)
//! \param [out] distance - Distance between the centres of the Earth and Moon (km)

void meeus_moon_geocentric(const double jd, double *lng, double *lat, double *distance) {
    // Equation (22.1), page 143
    const double T = (jd - JD_J2000) / 36525; // Julian centuries

    // Coefficients of equations (47.1) - (47.6), page 338 (degrees)
    static const double L_prime_coeff[5] = {218.3164477, 481267.88123421, -0.0015786, 1. / 538841, -1. / 65194000};
    static const double D_coeff[5] = {297.8501921, 445267.1114034, -0.0018819, 1. / 545868, -1. / 113065000};
    static const double M_coeff[4] = {357.5291092, 35999.0502909, -0.0001536, 1. / 24490000};
    static const double M_prime_coeff[5] = {134.9633964, 477198.8675055, 0.0087414, 1. / 69699, -1. / 14712000};
    static const double F_coeff[5] = {93.2720950, 483202.0175233, -0.0036539, -1. / 3526000, 1. / 863310000};
    static const double E_coeff[3] = {1, -0.002516, -0.0000074};

    // Moon's mean longitude, including the constant term of the effect of light travel time (radians)
    const double L_prime = fmod(polynomial_horner(T, L_prime_coeff, 5), 360) * DEGREE;

    // Mean elongation of the Moon (radians)
    const double D = fmod(polynomial_horner(T, D_coeff, 5), 360) * DEGREE;

    // Sun's mean anomaly (radians)
    const double M = fmod(polynomial_horner(T, M_coeff, 4), 360) * DEGREE;

    // Moon's mean anomaly (radians)
    const double M_prime = fmod(polynomial_horner(T, M_prime_coeff, 5), 360) * DEGREE;

    // Moon's argument of latitude; mean distance of the Moon from its ascending node (radians)
    const double F = fmod(polynomial_horner(T, F_coeff, 5), 360) * DEGREE;

    // Terms containing M must be multiplied by E, and terms containing 2M must be multiplied by E^2, to account for the
    // changing eccentricity of the Earth's orbit
    const double E = polynomial_horner(T, E_coeff, 3);
    const double E_power[3] = {1, E, E * E};

    // Additional arguments, due to the action of Venus, Jupiter, and the flattening of the Earth; page 338 (radians)
    const double A1 = (119.75 + 131.849 * T) * DEGREE;
    const double A2 = (53.09 + 479264.290 * T) * DEGREE;
    const double A3 = (313.45 + 481266.484 * T) * DEGREE;

    // Sum periodic terms in longitude (1e-6 degrees) and distance (metres)
    double sum_lng = 0, sum_distance = 0;
    for (int i = (int) (sizeof(moon_terms_lng_dist) / sizeof(moon_terms_lng_dist[0])) - 1; i >= 0; i--) {
        const int *t = moon_terms_lng_dist[i];
        const double argument = t[0] * D + t[1] * M + t[2] * M_prime + t[3] * F;
        const double eccentricity_factor = E_power[abs(t[1])];
        sum_lng += t[4] * eccentricity_factor * sin(argument);
        sum_distance += t[5] * eccentricity_factor * cos(argument);
    }

    // Sum periodic terms in latitude (1e-6 degrees)
    double sum_lat = 0;
    for (int i = (int) (sizeof(moon_terms_lat) / sizeof(moon_terms_lat[0])) - 1; i >= 0; i--) {
        const int *t = moon_terms_lat[i];
        const double argument = t[0] * D + t[1] * M + t[2] * M_prime + t[3] * F;
        sum_lat += t[4] * E_power[abs(t[1])] * sin(argument);
    }

    // Additive terms; page 338
    sum_lng += 3958 * sin(A1) + 1962 * sin(L_prime - F) + 318 * sin(A2);
    sum_lat += -2235 * sin(L_prime) + 382 * sin(A3) + 175 * sin(A1 - F) + 175 * sin(A1 + F) +
            127 * sin(L_prime - M_prime) - 115 * sin(L_prime + M_prime);

    // Position of the Moon; page 342
    *lng = fmod(L_prime + sum_lng * 1e-6 * DEGREE, 2 * M_PI);
    *lat = sum_lat * 1e-6 * DEGREE;
    *distance = 385000.56 + sum_distance * 1e-3;
    if (*lng < 0) *lng += 2 * M_PI;
}

//! ecliptic_j2000_to_icrf - Convert spherical ecliptic coordinates (J2000.0) into Cartesian equatorial coordinates
//! (J2000.0). See Chapter 13, page 93, and Chapter 26, page 171.
//! \param [in] lng - Ecliptic longitude (radians; J2000.0)
//! \param [in] lat - Ecliptic latitude (radians; J2000.0)
//! \param [in] radius - Distance (any unit)
//! \param [out] out - Three-component Cartesian vector (same unit as <radius>)

static void ecliptic_j2000_to_icrf(const double lng, const double lat, const double radius, double *out) {
    const double epsilon = OBLIQUITY_J2000 * DEGREE;
    const double x = radius * cos(lat) * cos(lng);
    const double y = radius * cos(lat) * sin(lng);
    const double z = radius * sin(lat);

    out[0] = x;
    out[1] = y * cos(epsilon) - z * sin(epsilon);
    out[2] = y * sin(epsilon) + z * cos(epsilon);
}

//! heliocentric_xyz - Calculate the geometric position of a planet or Pluto, relative to the centre of the Sun.
//! \param [in] body_id - The planet to query: 0=Mercury, 1=Venus, 2=Earth (its centre), 3=Mars ... 8=Pluto
//! \param [in] jd - Julian date (TT)
//! \param [out] out - Three-component Cartesian vector (AU; J2000.0 equatorial coordinates)

static void heliocentric_xyz(const int body_id, const double jd, double *out) {
    double lng, lat, radius;

    if (body_id == 8) {
        // The expressions for Pluto are already relative to the ecliptic and equinox of J2000.0
        meeus_pluto_heliocentric(jd, &lng, &lat, &radius);
    } else {
        // Convert VSOP87 coordinates from the ecliptic and equinox of date into J2000.0; Chapter 21, page 136
        double lng_date, lat_date;
        meeus_planet_heliocentric(body_id, jd, &lng_date, &lat_date, &radius);
        meeus_vsop87_to_fk5(jd, &lng_date, &lat_date);
        ecl_switch_epoch(jd, JD_J2000, lng_date, lat_date, &lng, &lat);
    }

    ecliptic_j2000_to_icrf(lng, lat, radius, out);
}

//! sun_barycentric_xyz - Calculate the position of the Sun relative to the solar system barycentre. Meeus only
//! gives heliocentric positions, but the rest of <ephemerisCompute> uses barycentric coordinates. We calculate the
//! position of the barycentre from the VSOP87 positions of the four giant planets. The other planets displace it by
//! less than 1e-5 AU. This has no effect on the direction in which objects appear.
//! \param [in] jd - Julian date (TT)
//! \param [out] out - Three-component Cartesian vector (AU; J2000.0 equatorial coordinates)

static void sun_barycentric_xyz(const double jd, double *out) {
    // Masses of Jupiter, Saturn, Uranus and Neptune (including their moons), relative to the Sun
    // See the IAU 2009 System of Astronomical Constants
    static const double masses[4] = {1 / 1047.348644, 1 / 3497.9018, 1 / 22902.98, 1 / 19412.26};

    double total_mass = 1;
    out[0] = out[1] = out[2] = 0;

    for (int i = 0; i < 4; i++) {
        double planet[3];
        heliocentric_xyz(4 + i, jd, planet);
        for (int j = 0; j < 3; j++) out[j] -= masses[i] * planet[j];
        total_mass += masses[i];
    }

    for (int j = 0; j < 3; j++) out[j] /= total_mass;
}

//! moon_geocentric_xyz - Calculate the position of the Moon, relative to the centre of the Earth.
//! \param [in] jd - Julian date (TT)
//! \param [out] out - Three-component Cartesian vector (AU; J2000.0 equatorial coordinates)

static void moon_geocentric_xyz(const double jd, double *out) {
    double lng_date, lat_date, lng, lat, distance;
    meeus_moon_geocentric(jd, &lng_date, &lat_date, &distance);

    // Convert from the ecliptic and equinox of date into J2000.0; Chapter 21, page 136
    ecl_switch_epoch(jd, JD_J2000, lng_date, lat_date, &lng, &lat);

    ecliptic_j2000_to_icrf(lng, lat, distance * 1e3 / GSL_CONST_MKSA_ASTRONOMICAL_UNIT, out);
}

//! apparent_geocentric_xyz - Calculate the apparent position of the Sun or a planet relative to the centre of the
//! Earth, corrected for light travel time and aberration, but not nutation. See Chapter 33, pages 224-225.
//!
//! Meeus shows that the combined effect of light travel time and aberration is obtained by calculating the positions
//! of both the planet and the Earth at the time when light left the planet. This assumes that the Earth moves in a
//! straight line while the light is travelling, which introduces an error of less than 0.05 arcsec, even for Pluto. For
//! the Sun, it is equivalent to the correction for aberration in Chapter 25, equation (25.10), page 167.
//! \param [in] body_id - The body to query: 0=Mercury, 1=Venus, 3=Mars ... 8=Pluto, 10=Sun
//! \param [in] jd - Julian date (TT)
//! \param [in] earth - The heliocentric position of the Earth at time <jd> (AU; J2000.0 equatorial coordinates)
//! \param [out] out - Three-component Cartesian vector (AU; J2000.0 equatorial coordinates)
//! \param [out] out_true - The position of the object relative to the centre of the Earth, corrected for light travel
//! time but not aberration (AU; J2000.0 equatorial coordinates)

static void apparent_geocentric_xyz(const int body_id, const double jd, const double *earth, double *out,
                                    double *out_true) {
    // Heliocentric positions of the object and the Earth. The Sun is always at the origin.
    double object_pos[3] = {0, 0, 0};
    double earth_pos[3] = {earth[0], earth[1], earth[2]};

    // First, calculate the light travel time from the object's current position
    if (body_id != 10) heliocentric_xyz(body_id, jd, object_pos);

    const double distance = gsl_hypot3(object_pos[0] - earth_pos[0],
                                       object_pos[1] - earth_pos[1],
                                       object_pos[2] - earth_pos[2]); // AU

    // Light travel time, equation (33.4), page 224 (days). Meeus uses the equivalent constant 0.0057755183 days / AU.
    const double light_travel_time = distance * GSL_CONST_MKSA_ASTRONOMICAL_UNIT / GSL_CONST_MKSA_SPEED_OF_LIGHT /
                                     86400;

    // Look up the positions of the object and the Earth at the time the light left the object
    if (body_id != 10) heliocentric_xyz(body_id, jd - light_travel_time, object_pos);
    heliocentric_xyz(2, jd - light_travel_time, earth_pos);

    for (int j = 0; j < 3; j++) out[j] = object_pos[j] - earth_pos[j];
    for (int j = 0; j < 3; j++) out_true[j] = object_pos[j] - earth[j];

    // This gives the direction of the object, but its length is affected by the component of the Earth's motion along
    // the line of sight. Rescale it to the distance that the light travelled.
    const double distance_light = gsl_hypot3(out_true[0], out_true[1], out_true[2]); // AU
    const double scaling = distance_light / gsl_hypot3(out[0], out[1], out[2]);
    for (int j = 0; j < 3; j++) out[j] *= scaling;
}

//! meeus_computeEphemeris - Main entry point for estimating the position, brightness, etc of an object using the
//! algorithms in Jean Meeus's Astronomical Algorithms. These are much less accurate than the DE4xx ephemerides, but do
//! not require any external data files. See the top of this file for the accuracy of each algorithm.
//!
//! All outputs are set to NaN if <jd> is more than 6000 years from J2000.0, or if the position of Pluto is requested
//! outside the period AD 1885-2099. Meeus's book does not include the orbital elements of asteroids and comets, and so
//! these are passed to <orbitalElements_computeEphemeris>.
//!
//!
//! \param [in] bodyId - The object ID number we want to query. 0=Mercury. 2=Earth/Moon barycentre. 9=Pluto. 10=Sun, etc
//! \param [in] jd - The Julian date to query; TT
//! \param [out] x - x,y,z position of body, in ICRF v2, in AU, relative to solar system barycentre.
//! \param [out] y - x points to RA=0. y points to J2000.0 RA=6h.
//! \param [out] z - z points to celestial north pole (of J2000.0).
//! \param [out] ra - Right ascension of the object (requested epoch; radians; geocentric or topocentric)
//! \param [out] dec - Declination of the object (requested epoch; radians; geocentric or topocentric)
//! \param [out] mag - Estimated V-band magnitude of the object
//! \param [out] phase - Phase of the object (0-1)
//! \param [out] angSize - Angular size of the object (diameter; arcseconds)
//! \param [out] phySize - Physical size of the object (diameter; metres)
//! \param [out] albedo - Albedo of the object (0-1)
//! \param [out] sunDist - Distance of the object from the Sun (AU)
//! \param [out] earthDist - Distance of the object from the Earth (AU)
//! \param [out] sunAngDist - Angular distance of the object from the Sun, as seen from the Earth (radians)
//! \param [out] theta_eso - Angular distance of the object from the Earth, as seen from the Sun (radians)
//! \param [out] eclipticLongitude - The ecliptic longitude of the object (J2000.0 radians)
//! \param [out] eclipticLatitude - The ecliptic latitude of the object (J2000.0 radians)
//! \param [out] eclipticDistance - The separation of the object from the Sun, in ecliptic longitude (radians)
//! \param [in] ra_dec_epoch - The epoch of the RA/Dec coordinates to output. Supply 2451545.0 for J2000.0.
//! \param [in] do_topocentric_correction - Boolean indicating whether to apply topocentric correction to (ra, dec)
//! \param [in] topocentric_latitude - Latitude (deg) of observer on Earth, if topocentric correction is applied.
//! \param [in] topocentric_longitude - Longitude (deg) of observer on Earth, if topocentric correction is applied.
void meeus_computeEphemeris(const int bodyId, const double jd, double *x, double *y, double *z, double *ra,
                            double *dec, double *mag, double *phase, double *angSize, double *phySize, double *albedo,
                            double *sunDist, double *earthDist, double *sunAngDist, double *theta_eso,
                            double *eclipticLongitude, double *eclipticLatitude,
                            double *eclipticDistance, const double ra_dec_epoch,
                            const int do_topocentric_correction, const double topocentric_latitude,
                            const double topocentric_longitude) {
    // Boolean flags indicating whether this is the Earth, Earth-Moon barycentre or Moon (which need special treatment)
    const int is_earth = (bodyId == 19);
    const int is_emb = (bodyId == 2);
    const int is_moon = (bodyId == 9);

    // Asteroids and comets are not included in Meeus's book, so use orbital elements
    if (bodyId >= ASTEROIDS_OFFSET) {
        orbitalElements_computeEphemeris(bodyId, jd, x, y, z, ra, dec, mag, phase, angSize, phySize, albedo, sunDist,
                                         earthDist, sunAngDist, theta_eso, eclipticLongitude, eclipticLatitude,
                                         eclipticDistance, ra_dec_epoch,
                                         do_topocentric_correction, topocentric_latitude, topocentric_longitude);
        return;
    }

    // Reject queries for unrecognised objects, and queries which are outside the time span of the algorithms
    const int body_valid = is_earth || ((bodyId >= 0) && (bodyId <= 10));
    const int jd_valid = (bodyId == 8)
                             ? ((jd >= PLUTO_JD_MIN) && (jd < PLUTO_JD_MAX))
                             : ((jd >= MEEUS_JD_MIN) && (jd <= MEEUS_JD_MAX));
    if ((!body_valid) || (!jd_valid)) {
        *x = *y = *z = *ra = *dec = *mag = *phase = *angSize = *phySize = *albedo = GSL_NAN;
        *sunDist = *earthDist = *sunAngDist = *theta_eso = GSL_NAN;
        *eclipticLongitude = *eclipticLatitude = *eclipticDistance = GSL_NAN;
        return;
    }

    // Position of the Sun, relative to the solar system barycentre (AU). This moves by only ~6 km in the time that its
    // light takes to reach us, and so we neglect light travel time.
    double sun[3];
    sun_barycentric_xyz(jd, sun);

    // Position of the Earth, relative to the Sun (AU)
    double earth_heliocentric[3];
    heliocentric_xyz(2, jd, earth_heliocentric);

    // Position of the Earth, relative to the solar system barycentre (AU)
    const double earth[3] = {
        sun[0] + earth_heliocentric[0],
        sun[1] + earth_heliocentric[1],
        sun[2] + earth_heliocentric[2]
    };

    // Apparent position of the object, relative to the centre of the Earth (AU)
    double object[3] = {0, 0, 0};

    // Position of the object, relative to the centre of the Earth, without correction for aberration (AU)
    double object_true[3] = {0, 0, 0};

    if (is_moon || is_emb) {
        moon_geocentric_xyz(jd, object);

        if (is_emb) {
            // The Earth-Moon barycentre is a fixed fraction of the way from the Earth to the Moon.
            // See <jpl.c> for the source of these masses.
            const double earth_mass = 0.8887692390113509e-9;
            const double moon_mass = 0.1093189565989898e-10;
            const double moon_earth_mass_ratio = moon_mass / (moon_mass + earth_mass);
            for (int j = 0; j < 3; j++) object[j] *= moon_earth_mass_ratio;
        }

        // The effects of light travel time and aberration on the Moon's position almost exactly cancel
        for (int j = 0; j < 3; j++) object_true[j] = object[j];
    } else if (!is_earth) {
        apparent_geocentric_xyz(bodyId, jd, earth_heliocentric, object, object_true);
    }

    *x = earth[0] + object[0];
    *y = earth[1] + object[1];
    *z = earth[2] + object[2];

    // Position of the Sun, relative to the centre of the Earth
    double sun_geocentric[3], sun_geocentric_true[3];
    apparent_geocentric_xyz(10, jd, earth_heliocentric, sun_geocentric, sun_geocentric_true);

    // Convert positions to be relative to the solar system barycentre
    double pos_object[3], pos_object_apparent[3], pos_sun_apparent[3];
    for (int j = 0; j < 3; j++) {
        pos_object[j] = earth[j] + object_true[j];
        pos_object_apparent[j] = earth[j] + object[j];
        pos_sun_apparent[j] = earth[j] + sun_geocentric[j];
    }

    // Populate other quantities, like the brightness, RA and Dec of the object, based on its XYZ position. As in
    // <jpl_computeEphemeris>, body 2 is used for both the Earth and the Earth-Moon barycentre.
    magnitudeEstimate(is_earth ? 2 : bodyId, pos_object, pos_object_apparent, earth, sun, pos_sun_apparent, ra,
                      dec, mag, phase, angSize, phySize,
                      albedo, sunDist, earthDist, sunAngDist, theta_eso, eclipticLongitude, eclipticLatitude,
                      eclipticDistance, ra_dec_epoch, jd,
                      do_topocentric_correction, topocentric_latitude, topocentric_longitude);
}

//! meeus_shutdown - Free malloced memory within this module. This module does not allocate any memory, so there is
//! nothing to do.

void meeus_shutdown() {
}
