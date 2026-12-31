// magnitudeEstimate.h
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

#ifndef MAGNITUDEESTIMATE_H
#define MAGNITUDEESTIMATE_H 1

#ifndef MAGNITUDEESTIMATE_C
extern double *albedo_array;
extern double *phy_size_array;
#endif

void magnitudeEstimate_init();

void magnitudeEstimate_shutdown();

void correct_for_aberration(const double *pos_true, const double *pos_earth, const double *earth_velocity,
                            double *pos_apparent);

void magnitudeEstimate(int body_id, const double *pos_object, const double *pos_object_apparent,
                       const double *pos_earth, const double *pos_sun, const double *pos_sun_apparent,
                       double *ra, double *dec, double *mag, double *phase, double *angSize,
                       double *phySize, double *albedoOut, double *sunDist, double *earthDist, double *sunAngDist,
                       double *theta_eso, double *eclipticLongitude, double *eclipticLatitude,
                       double *eclipticDistance, double ra_dec_epoch, double julian_date,
                       int do_topocentric_correction, double topocentric_latitude, double topocentric_longitude);

void earthTopocentricPositionICRF(double *out, double lat, double lng, double radius_in_earth_radii,
                                  const double *pos_earth, double epoch, double sidereal_time);

#endif
