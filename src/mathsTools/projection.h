// projection.h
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

#ifndef PROJECTION_H
#define PROJECTION_H 1

#include "settings/chart_config.h"

#ifndef PROJECTION_C
extern double epoch_j2000;
#endif

void galactic_project(double ra_j2000, double dec_j2000, double *l_out, double *b_out);

void inv_galactic_project(double *ra_j2000_out, double *dec_j2000_out, double l, double b);

void alt_az(double ra_epoch, double dec_epoch, double julian_date, double latitude, double longitude, double *alt,
            double *az);

void inv_alt_az(double alt, double az, double julian_date, double latitude, double longitude,
                double *ra_epoch_out, double *dec_epoch_out);

void convert_ra_dec_to_selected_coordinates(const chart_config *s, int coords,
                                            double ra_epoch, double dec_epoch,
                                            double ra_dec_input_epoch,
                                            double *lat_out, double *lng_out);

void convert_selected_coordinates_to_ra_dec(const chart_config *s, int coords,
                                            double lng_in, double lat_in,
                                            double ra_dec_output_epoch,
                                            double *ra_epoch_out, double *dec_epoch_out);

void plane_project_flat(double *x, double *y, const chart_config *s,
                        double ra, double dec, double ra_dec_epoch);

void plane_project_peters(double *x, double *y, const chart_config *s,
                          double ra, double dec, double ra_dec_epoch);

void plane_project_multilatitude(double *x, double *y, const chart_config *s,
                                 double ra, double dec, double ra_dec_epoch);

void plane_project_spherical(double *x, double *y, const chart_config *s,
                             double ra, double dec, double ra_dec_epoch);

void plane_project(double *x, double *y, const chart_config *s,
                   double ra, double dec, double ra_dec_epoch, int allow_below_horizon);

void inv_plane_project_flat(double *ra, double *dec, double ra_dec_output_epoch,
                            const chart_config *s, double x, double y);

void inv_plane_project_peters(double *ra, double *dec, double ra_dec_output_epoch,
                              const chart_config *s, double x, double y);

void inv_plane_project_multilatitude(double *ra, double *dec, double ra_dec_output_epoch,
                                     const chart_config *s, double x, double y);

void inv_plane_project_spherical(double *ra, double *dec, double ra_dec_output_epoch,
                                 const chart_config *s, double x, double y);

void inv_plane_project(double *ra, double *dec, double ra_dec_output_epoch,
                       const chart_config *s, double x, double y);

#endif
