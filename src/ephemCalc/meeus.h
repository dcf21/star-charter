// meeus.h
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

#ifndef MEEUS_H
#define MEEUS_H 1

void meeus_planet_heliocentric(int body_id, double jd, double *lng, double *lat, double *radius);

void meeus_vsop87_to_fk5(double jd, double *lng, double *lat);

void meeus_pluto_heliocentric(double jd, double *lng, double *lat, double *radius);

void meeus_moon_geocentric(double jd, double *lng, double *lat, double *distance);

void meeus_computeEphemeris(int bodyId, double jd, double *x, double *y, double *z, double *ra,
                            double *dec, double *mag, double *phase, double *angSize, double *phySize, double *albedo,
                            double *sunDist, double *earthDist, double *sunAngDist, double *theta_eso,
                            double *eclipticLongitude, double *eclipticLatitude,
                            double *eclipticDistance, double ra_dec_epoch,
                            int do_topocentric_correction, double topocentric_latitude, double topocentric_longitude);

void meeus_shutdown();

#endif
