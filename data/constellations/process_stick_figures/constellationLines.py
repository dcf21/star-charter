#!/usr/bin/python3
# -*- coding: utf-8 -*-
# constellationLines.py
#
# -------------------------------------------------
# Copyright 2015-2027 Dominic Ford
#
# This file is part of StarCharter.
#
# StarCharter is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation, either version 3 of the License, or
# (at your option) any later version.
#
# StarCharter is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with StarCharter.  If not, see <https://www.gnu.org/licenses/>.
# -------------------------------------------------

"""
This script takes the designs for stick figures to represent the 88 astronomical constellations, which are defined in
the files in the <input> directory, and we convert these designs into alternative data formats. These input design files
list sequences of stars to connect, referenced by their Hipparcos numbers. For ease of use, we now output these designs
in a range of alternative formats, such as listing the RA and Dec of the stars, rather than their Hipparcos numbers.
"""

import os
import sys
import copy
import logging
import json
import gzip

from math import asin, atan2, cos, hypot, pi, sin
from typing import Any, Dict, List, Sequence, Tuple, Union

# A list of the input files we are to process, containing various designs of stick figures
input_files: List[Dict[str, str]] = [
    {
        'filename': "../constellation_lines_iau.dat",
        'output_stub': "output/constellation_lines_iau"
    },
    {
        'filename': "../constellation_lines_rey.dat",
        'output_stub': "output/constellation_lines_rey"
    },
    {
        'filename': "../constellation_lines_simplified.dat",
        'output_stub': "output/constellation_lines_simplified"
    },
]

# A list of the output formats we are to copy each set of stick figures into
output_formats: List[Dict[str, Any]] = [
    {
        'name': "by_HR",
        'fields': ['hr_number'],
        'mark_stars_in_neighbouring_constellations': True,
        'wrap_at_ra_0': False,
        'description': """
###
## Each line of this file lists a pair of stars, referenced by their catalogue
## numbers within the Yale Bright Star catalogue. To construct stick figures,
## draw a line between each of the pairs of stars defined on the lines of this
## file.  
        """
    },
    {
        'name': "by_RA_Dec",
        'fields': ['ra', 'dec'],
        'trailing_fields': ['pm_ra', 'pm_dec'],
        'mark_stars_in_neighbouring_constellations': False,
        'wrap_at_ra_0': False,
        'description': """
###
## Each line of this file lists a pair of stars, referenced by their right
## ascensions (col 2 and 4) and declinations (col 3 and 5), in degrees, ICRS,
## for epoch J2000.0. To construct stick figures, draw a line between each of
## the pairs of stars defined on the lines of this file.
##
## Columns 6 and 7 list the proper motion of the first star, and columns 8 and
## 9 the proper motion of the second star, as mu_alpha * cos(delta) and
## mu_delta, in milliarcseconds per year. These allow the stick figures to be
## drawn at epochs other than J2000.0.
        """
    },
    {
        'name': "by_RA_Dec_wrapped",
        'fields': ['ra', 'dec'],
        'trailing_fields': ['pm_ra', 'pm_dec'],
        'mark_stars_in_neighbouring_constellations': False,
        'wrap_at_ra_0': True,
        'description': """
###
## Each line of this file lists a pair of stars, referenced by their right
## ascensions (col 2 and 4) and declinations (col 3 and 5), in degrees, ICRS,
## for epoch J2000.0. To construct stick figures, draw a line between each of
## the pairs of stars defined on the lines of this file.
##
## Columns 6 and 7 list the proper motion of the first star, and columns 8 and
## 9 the proper motion of the second star, as mu_alpha * cos(delta) and
## mu_delta, in milliarcseconds per year. These allow the stick figures to be
## drawn at epochs other than J2000.0.
##
## To aid with drawing all-sky charts with RA=23h59m on the far left and RA=0h
## on the far right, sticks which cross this line are repeated twice, since they
## need to be drawn on both sides of the chart. The first time, the lines are
## written with one end expressed as being at RA<0h. The second time, the same
## line is written with the other end being at RA>24h.
"""
    }
]

# The epoch of the positions in the Hipparcos catalogue, and the epoch to which we propagate them
hipparcos_epoch: float = 1991.25
output_epoch: float = 2000.0


def propagate_position(ra: float, dec: float, pm_ra: float, pm_dec: float, years: float) -> Tuple[float, float]:
    """
    Propagate a star's position along a great circle according to its proper motion.

    :param ra:
        Right ascension, degrees
    :param dec:
        Declination, degrees
    :param pm_ra:
        Proper motion mu_alpha * cos(delta), mas/year
    :param pm_dec:
        Proper motion mu_delta, mas/year
    :param years:
        Time interval to propagate position over, years
    :return:
        New (RA, Dec), degrees
    """
    mu: float = hypot(pm_ra, pm_dec)
    if mu == 0 or years == 0:
        return ra, dec
    a: float = ra * pi / 180
    d: float = dec * pi / 180
    theta: float = mu * years * pi / 180 / 3600 / 1000

    # Unit vector to star, and unit vectors pointing in directions of increasing RA and Dec
    p = (cos(d) * cos(a), cos(d) * sin(a), sin(d))
    e_ra = (-sin(a), cos(a), 0.)
    e_dec = (-sin(d) * cos(a), -sin(d) * sin(a), cos(d))

    q = [p[i] * cos(theta) + (pm_ra * e_ra[i] + pm_dec * e_dec[i]) / mu * sin(theta) for i in range(3)]
    return (atan2(q[1], q[0]) * 180 / pi + 360) % 360, asin(max(-1., min(1., q[2]))) * 180 / pi


def read_bright_star_catalogue() -> Dict[int, Dict[str, Union[int, float]]]:
    """
    Read the Yale Bright Star Catalog to produce an index of the positions of stars referenced by HD number.
    """
    stars_by_hd: Dict[int, Dict[str, Union[int, float]]] = {}
    hr_number: int
    line_str: str

    # Read input catalog, line by line
    for hr_number, line_str in enumerate(gzip.open("../downloads/ybsc.gz", "rt")):
        try:
            hd_number: int = int(line_str[25:31])
            ra_hrs: float = float(line_str[75:77])
            ra_min: float = float(line_str[77:79])
            ra_sec: float = float(line_str[79:83])
            dec_neg: bool = (line_str[83] == '-')
            dec_deg: float = float(line_str[84:86])
            dec_min: float = float(line_str[86:88])
            dec_sec: float = float(line_str[88:90])
            mag: float = float(line_str[102:107])
        except ValueError:
            continue

        # Proper motion, mu_alpha * cos(delta) and mu_delta, converted from arcsec/yr into mas/yr
        try:
            pm_ra: float = float(line_str[148:154]) * 1000
            pm_dec: float = float(line_str[154:160]) * 1000
        except ValueError:
            pm_ra = pm_dec = 0.

        # Output RA and Dec in degrees
        ra: float = (ra_hrs + (ra_min + (ra_sec / 60)) / 60) / 12 * 180.0
        dec: float = (dec_deg + (dec_min + (dec_sec / 60)) / 60) / 180 * 180.0

        # Fix the sign of the declination
        if dec_neg:
            dec = -dec

        # Create an information data structure describing this star
        stars_by_hd[hd_number] = {
            "hr_number": hr_number,
            "mag": mag,
            "ra": ra,
            "dec": dec,
            "pm_ra": pm_ra,
            "pm_dec": pm_dec
        }

    logging.info("Read the Bright Star Catalogue. Found {:d} entries.".format(len(stars_by_hd)))
    return stars_by_hd


def read_hipparcos_catalogue(stars_by_hd: Dict[int, Dict[str, Union[int, float]]]) \
        -> Dict[int, Dict[str, Union[int, float]]]:
    """
    Read the Hipparcos catalogue, and insert HIP numbers into our catalog of star positions by HD number. We also
    record each star's Hipparcos position (propagated to epoch J2000.0) and proper motion.
    """
    stars_by_hip: Dict[int, Dict[str, Union[int, float]]] = {}
    line_str: str

    # Read input catalog, line by line
    for line_str in gzip.open("../downloads/hip_main.dat.gz", "rt"):
        try:
            hip_number: int = int(line_str[2: 14])
            hd_number: int = int(line_str[390:396])
        except ValueError:
            continue
        if hd_number in stars_by_hd:
            star: Dict[str, Union[int, float]] = {
                **stars_by_hd[hd_number],
                "hd_number": hd_number,
                "ra_pm": stars_by_hd[hd_number]['ra'],
                "dec_pm": stars_by_hd[hd_number]['dec']
            }

            # Use the Hipparcos astrometry, where available. Otherwise, fall back on the Bright Star Catalogue, whose
            # positions are already for epoch J2000.0
            try:
                ra_hip: float = float(line_str[51:63])  # degrees, ICRS, epoch J1991.25
                dec_hip: float = float(line_str[64:76])  # degrees, ICRS, epoch J1991.25
                pm_ra: float = float(line_str[87:95])  # mu_alpha * cos(delta), mas/yr
                pm_dec: float = float(line_str[96:104])  # mas/yr
                star['ra_pm'], star['dec_pm'] = propagate_position(ra=ra_hip, dec=dec_hip,
                                                                   pm_ra=pm_ra, pm_dec=pm_dec,
                                                                   years=output_epoch - hipparcos_epoch)
                star['pm_ra'] = pm_ra
                star['pm_dec'] = pm_dec
            except ValueError:
                pass

            stars_by_hip[hip_number] = star

    logging.info("Read the Hipparcos Catalogue. Found {:d} entries.".format(len(stars_by_hip)))
    return stars_by_hip


def fetch_star_coordinates(hip_number_str: str, stars_by_hip: Dict[int, Dict[str, Union[int, float]]]) -> dict:
    """
    Fetch the celestial coordinates and properties of a star, reference by its HIP number
    """

    # A few constellation stick figures use stars which are in neighbouring constellations. These are denoted by a star
    # after the star's HIP number
    star_in_neighbouring_constellation: bool = hip_number_str.endswith('*')

    if star_in_neighbouring_constellation:
        hip_number_str = hip_number_str[:-1]

    # Extract the integer part of the HIP number, without the possible asterisk
    hip_number_int: int = int(hip_number_str)

    try:
        star_description: Dict[str, Union[int, float]] = stars_by_hip[hip_number_int]
    except KeyError:
        logging.info("No match to star HIP {:d}".format(hip_number_int))
        raise
    return {
        "hip_number_str": hip_number_str,
        "wrong_constellation": star_in_neighbouring_constellation,
        "hr_number": star_description['hr_number'],
        "ra": star_description['ra_pm'],
        "dec": star_description['dec_pm'],
        "pm_ra": star_description['pm_ra'],
        "pm_dec": star_description['pm_dec']
    }


def read_input_file(input_filename: str, stars_by_hip: Dict[int, Dict[str, Union[int, float]]]) -> dict:
    """
    Read an input file describing a set of constellation stick figures, and parse it into a Python dictionary.
    """
    # We preserve all the comment lines at the top of the input file, which we repeat at the top of the output files
    output_file_header: str = ""
    sticks: List[dict] = []
    current_constellation: str = "???"

    # Loop over the lines in the input file, which defines stick figures as a list of Hipparcos catalogue numbers
    with open(input_filename) as f:
        for line in f:
            line: str = line.strip()
            words: Sequence[str] = line.split()

            # Ignore blank lines
            if line == "":
                continue

            # The magic symbol ### tells us to insert a description of the specific format of the output file
            elif line == "###":
                output_file_header += "{format_specific_instructions}\n"

            # Ignore lines which start ##, which contain specific format of the input file
            elif line.startswith("##"):
                continue

            # Copy comment lines which start # into the output file(s)
            elif line.startswith("#"):
                output_file_header += "{}\n".format(line)

            # Lines which start * tell us we're starting a new constellation
            elif line.startswith("*"):
                current_constellation = words[1]

            # Lines which start [ contain JSON-formatted lists of the Hipparcos numbers of stars to connect
            elif line.startswith('['):
                star_hipparcos_numbers = json.loads(line)

                # Loop over the list of star numbers, adding a line between each consecutive pair of stars
                for index in range(1, len(star_hipparcos_numbers)):
                    sticks.append({
                        'constellation': current_constellation,
                        'line_start': fetch_star_coordinates(hip_number_str=star_hipparcos_numbers[index - 1],
                                                             stars_by_hip=stars_by_hip),
                        'line_end': fetch_star_coordinates(hip_number_str=star_hipparcos_numbers[index],
                                                           stars_by_hip=stars_by_hip),
                    })

            # We could not parse this line!
            else:
                raise ValueError("Could not read the line\n{}".format(line))

    return {
        'output_file_header': output_file_header,
        'sticks': sticks
    }


def convert_stick_figures() -> None:
    """
    Many entry point to convert all data files describing a set of stick figures into all the requested output formats.
    """
    # Read the input catalogues we need
    stars_by_hd: Dict[int, Dict[str, Union[int, float]]] = read_bright_star_catalogue()
    stars_by_hip: Dict[int, Dict[str, Union[int, float]]] = read_hipparcos_catalogue(stars_by_hd=stars_by_hd)

    # Make sure that output directory exists
    os.system("mkdir -p output")
    os.system("rm -f output/*")

    # Process each input file in turn
    for input_file in input_files:
        input_data: dict = read_input_file(input_filename=input_file['filename'],
                                           stars_by_hip=stars_by_hip)

        # Write each output file into each output format
        for output_format in output_formats:

            # Work out filename for the processed version of this file
            output_filename: str = "{}_{}.dat".format(input_file['output_stub'], output_format['name'])

            # Create output file
            with open(output_filename, "wt") as f:

                # Write comment lines at the top of the file
                f.write("""
## {output_filename}

{comments}
""".format(output_filename=output_filename,
           comments=input_data['output_file_header'].format(
               format_specific_instructions=output_format['description'].strip()
           )
           ))

                # Add each stick to the file in turn, one stick on each line
                current_constellation: str = "???"
                stick: dict
                for stick in input_data['sticks']:

                    # Leave a blank line each time we start a new constellation
                    if stick['constellation'] != current_constellation:
                        current_constellation = stick['constellation']
                        f.write("\n")

                    # If we're wrapping at RA=0, we may need to output this stick twice
                    stick_split: Sequence[dict] = (stick,)

                    if output_format['wrap_at_ra_0']:
                        wrap_this_stick: bool = (
                                ((stick['line_start']['ra'] > 270) and (stick['line_end']['ra'] < 90)) or
                                ((stick['line_end']['ra'] > 270) and (stick['line_start']['ra'] < 90)))

                        if wrap_this_stick:
                            stick_split = [copy.deepcopy(stick) for i in range(2)]

                            while stick_split[0]['line_start']['ra'] > 270:
                                stick_split[0]['line_start']['ra'] -= 360
                            while stick_split[0]['line_end']['ra'] > 270:
                                stick_split[0]['line_end']['ra'] -= 360

                            while stick_split[0]['line_start']['ra'] < 90:
                                stick_split[0]['line_start']['ra'] += 360
                            while stick_split[0]['line_end']['ra'] < 90:
                                stick_split[0]['line_end']['ra'] += 360

                    # Write this stick to the output file
                    item: dict
                    for item in stick_split:
                        f.write("{:18} ".format(current_constellation))
                        star: str
                        # Fields listed for each star in turn, followed by any trailing fields for each star in turn
                        for field_list in (output_format['fields'], output_format.get('trailing_fields', [])):
                            for star in ('line_start', 'line_end'):
                                field: str
                                for field in field_list:
                                    value: Union[int, float] = item[star][field]
                                    if isinstance(value, int):
                                        f.write("{:12d} ".format(value))
                                    else:
                                        f.write("{:12f} ".format(value))
                        f.write("\n")


# If we're run from the command-line, then execute <convert_stick_figures> right away
if __name__ == "__main__":
    logging.basicConfig(level=logging.INFO,
                        stream=sys.stdout,
                        format='[%(asctime)s] %(levelname)s:%(filename)s:%(message)s',
                        datefmt='%d/%m/%Y %H:%M:%S')
    logger = logging.getLogger(__name__)
    logger.info(__doc__.strip())

    convert_stick_figures()
