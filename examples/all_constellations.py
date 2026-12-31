#!/usr/bin/python3
# all_constellations.py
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
Plot star charts showing all 88 constellations in turn
"""

import logging
import multiprocessing
import os
import re
import sys

from math import log
from typing import Final, List, Sequence, Tuple

# List of all constellations, and details of the plot to produce for each one
# Abbreviated name, full name, central RA (hr), central Dec (deg), angular width of field of view (deg)
# Each chart is centred on the middle of the constellation's boundary, as projected onto the chart, and is sized so
# that the constellation fills at least 70% (usually 75-85%) of the chart's height or width, while leaving room for
# the names of the neighbouring constellations.
constellations_list: Sequence[Tuple[str, str, float, float, float]] = (
    ('AND', 'Andromeda', 0.78, 38.8, 63.1),
    ('ANT', 'Antlia', 10.23, -32.9, 30.4),
    ('APS', 'Apus', 16.20, -76.3, 31.4),
    ('AQR', 'Aquarius', 22.28, -11.5, 65.7),
    ('AQL', 'Aquila', 19.67, 3.5, 56.8),
    ('ARA', 'Ara', 17.36, -56.7, 49.6),
    ('ARI', 'Aries', 2.61, 21.1, 39.4),
    ('AUR', 'Auriga', 6.02, 42.4, 53.0),
    ('BOO', 'Bootes', 14.55, 31.5, 86.7),
    ('CAE', 'Caelum', 4.73, -37.9, 49.0),
    ('CAM', 'Camelopardalis', 5.56, 75.0, 85.0),
    ('CNC', 'Cancer', 8.65, 20.0, 49.6),
    ('CVN', 'Canes Venatici', 13.14, 40.5, 46.6),
    ('CMA', 'Canis Major', 6.84, -22.3, 41.6),
    ('CMI', 'Canis Minor', 7.65, 6.4, 25.4),
    ('CAP', 'Capricornus', 21.05, -18.4, 36.6),
    ('CAR', 'Carina', 8.44, -65.3, 58.7),
    ('CAS', 'Cassiopeia', 0.97, 63.5, 65.4),
    ('CEN', 'Centaurus', 13.15, -48.6, 75.8),
    ('CEP', 'Cepheus', 21.94, 74.2, 75.7),
    ('CET', 'Cetus', 1.68, -7.9, 71.5),
    ('CHA', 'Chamaeleon', 10.69, -80.5, 24.7),
    ('CIR', 'Circinus', 14.70, -63.3, 28.9),
    ('COL', 'Columba', 5.85, -35.5, 30.8),
    ('COM', 'Coma Berenices', 12.79, 23.5, 37.7),
    ('CRA', 'Corona Australis', 18.64, -41.4, 18.8),
    ('CRB', 'Corona Borealis', 15.84, 32.8, 26.7),
    ('CRV', 'Corvus', 12.44, -18.5, 25.5),
    ('CRT', 'Crater', 11.40, -16.0, 34.8),
    ('CRU', 'Crux', 12.45, -60.3, 17.1),
    ('CYG', 'Cygnus', 20.58, 44.9, 60.4),
    ('DEL', 'Delphinus', 20.69, 11.7, 34.4),
    ('DOR', 'Dorado', 4.98, -60.3, 42.1),
    ('DRA', 'Draco', 16.65, 72.9, 85.7),
    ('EQU', 'Equuleus', 21.19, 7.8, 19.8),
    ('ERI', 'Eridanus', 3.80, -30.9, 122.6),
    ('FOR', 'Fornax', 2.80, -32.1, 33.5),
    ('GEM', 'Gemini', 7.04, 22.8, 54.1),
    ('GRU', 'Grus', 22.45, -46.8, 38.7),
    ('HER', 'Hercules', 17.51, 28.7, 105.8),
    ('HOR', 'Horologium', 3.43, -53.9, 51.6),
    ('HYA', 'Hydra', 11.37, -17.2, 113.2),
    ('HYI', 'Hydrus', 2.73, -70.9, 47.1),
    ('IND', 'Indus', 21.52, -60.6, 57.5),
    ('LAC', 'Lacerta', 22.47, 46.2, 40.4),
    ('LEO', 'Leo', 10.66, 13.7, 74.1),
    ('LMI', 'Leo Minor', 10.28, 32.3, 34.9),
    ('LEP', 'Lepus', 5.58, -19.2, 32.9),
    ('LIB', 'Libra', 15.20, -15.3, 54.6),
    ('LUP', 'Lupus', 15.30, -43.2, 48.9),
    ('LYN', 'Lynx', 8.24, 49.0, 58.3),
    ('LYR', 'Lyra', 18.85, 36.8, 41.2),
    ('MEN', 'Mensa', 5.49, -77.8, 29.6),
    ('MIC', 'Microscopium', 20.96, -36.4, 33.0),
    ('MON', 'Monoceros', 7.06, 0.2, 43.7),
    ('MUS', 'Musca', 12.56, -70.5, 21.9),
    ('NOR', 'Norma', 15.97, -51.5, 41.0),
    ('OCT', 'Octans', 20.28, -84.6, 46.2),
    ('OPH', 'Ophiuchus', 17.40, -7.9, 81.3),
    ('ORI', 'Orion', 5.57, 6.0, 62.3),
    ('PAV', 'Pavo', 19.51, -66.6, 36.6),
    ('PEG', 'Pegasus', 22.70, 19.8, 63.6),
    ('PER', 'Perseus', 3.37, 45.8, 54.1),
    ('PHE', 'Phoenix', 0.93, -49.5, 40.1),
    ('PIC', 'Pictor', 5.55, -54.1, 47.2),
    ('PSC', 'Pisces', 0.47, 14.0, 78.5),
    ('PSA', 'Piscis Austrinus', 22.28, -31.0, 26.6),
    ('PUP', 'Puppis', 7.46, -31.8, 89.6),
    ('PYX', 'Pyxis', 8.95, -27.5, 37.1),
    ('RET', 'Reticulum', 3.92, -60.2, 27.5),
    ('SGE', 'Sagitta', 19.66, 19.0, 23.4),
    ('SGR', 'Sagittarius', 19.02, -29.4, 64.3),
    ('SCO', 'Scorpius', 16.83, -27.5, 78.5),
    ('SCL', 'Sculptor', 0.44, -32.9, 51.1),
    ('SCT', 'Scutum', 18.67, -9.9, 22.6),
    ('SER1', 'Serpens Caput', 15.78, 11.0, 65.3),
    ('SER2', 'Serpens Cauda', 18.13, -5.0, 42.3),
    ('SEX', 'Sextans', 10.27, -2.6, 33.9),
    ('TAU', 'Taurus', 4.63, 15.4, 60.8),
    ('TEL', 'Telescopium', 19.32, -51.7, 28.6),
    ('TRI', 'Triangulum', 2.17, 31.6, 22.2),
    ('TRA', 'Triangulum Australe', 16.08, -65.8, 20.4),
    ('TUC', 'Tucana', 23.74, -66.5, 37.5),
    # Ursa Major is zoomed in further (95% fill) to reduce clutter, at the cost of some neighbouring names
    ('UMA', 'Ursa Major', 11.30, 53.1, 80.7),
    ('UMI', 'Ursa Minor', 14.88, 78.7, 48.8),
    ('VEL', 'Vela', 9.62, -48.2, 40.3),
    ('VIR', 'Virgo', 13.41, -4.3, 72.2),
    ('VOL', 'Volans', 7.83, -70.2, 22.1),
    ('VUL', 'Vulpecula', 20.22, 24.8, 43.8)
)

# Template configuration file that we use to make all the star charts
template_configuration: Final[str] = """
DEFAULTS
ra_central={ra}
dec_central={dec}
angular_width={angular_width}
width=25.0
aspect=0.63
show_grid_lines=1
constellation_boundaries=1
constellation_sticks=1
constellation_stick_design={stick_design}
constellation_highlight={constellation_abbrev}
label_constellation_highlight_only=1
constellations_capitalise=1
constellation_label_size=1.4
coords=ra_dec
projection=stereographic
star_names=1
#star_catalogue_numbers=1
#star_catalogue=hipparcos
star_flamsteed_labels=0
constellation_names=1
mag_min={mag_min}
mag_step=1
mag_alpha=1.3754439
mag_size_maximum_permitted=2.8
solar_system_topocentric_correction=0
ephemeris_coords=ra_dec
dso_mag_min={dso_mag_min}

CHART
output_filename={output_dir}/{output_filename}.png
"""


def draw_constellation_charts() -> None:
    """
    Create diagrams of all the constellations in parallel.
    """
    os.system("mkdir -p output/constellations")

    # Compile list of all the arguments we will pass to <draw_chart>
    arguments: List[Tuple[str, str, float, float, float, str]] = []

    # Loop through each constellation in turn
    for item in constellations_list:
        # Use each of two sets of constellation figures
        for stick_design in ('iau', 'rey', 'simplified'):
            # Unpack constellation information tuple
            abbrev, name, ra, dec, fov = item

            arguments.append(
                (abbrev, name, ra, dec, fov, stick_design)
            )

    # Create all charts in parallel
    p = multiprocessing.Pool()
    p.starmap(draw_chart, arguments)


def draw_chart(abbrev: str, name: str, ra: float, dec: float, fov: float, stick_design: str) -> None:
    """
    Create a single constellation chart.

    :param abbrev:
        The three-letter abbreviation of the constellation to highlight.
    :param name:
        The name of the constellation, used in the output filename.
    :param ra:
        The right ascension of the centre of the chart.
    :param dec:
        The declination of the centre of the chart (degrees).
    :param fov:
        The angular width of the chart (degrees).
    :param stick_design:
        The set of constellation stick figures to draw (e.g. iau, rey or simplified).
    :return:
        None
    """

    # Logging update
    output_filename: str = "{}_{}".format(name, stick_design)
    output_filename_no_spaces: str = re.sub(" ", "_", output_filename)
    logging.info("Working on <{}>".format(output_filename_no_spaces))

    # Create configuration file
    config_filename = "/tmp/constellation_chart_{}.sch".format(output_filename_no_spaces)
    with open(config_filename, "w") as out:
        out.write(template_configuration.format(
            output_dir="output/constellations",
            output_filename=output_filename_no_spaces,
            stick_design=stick_design,
            constellation_abbrev=abbrev,
            mag_min=7.0 - log(fov / 50) / log(1.5),
            dso_mag_min=7.5 - log(fov / 50) / log(1.5),
            ra=ra,
            dec=dec,
            angular_width=fov))

    # Make star chart
    os.system("../bin/starchart.bin {}".format(config_filename))


# Do it right away if we're run as a script
if __name__ == "__main__":
    logging.basicConfig(level=logging.INFO,
                        stream=sys.stdout,
                        format='[%(asctime)s] %(levelname)s:%(filename)s:%(message)s',
                        datefmt='%d/%m/%Y %H:%M:%S')
    logger = logging.getLogger(__name__)
    logger.info(__doc__.strip())

    draw_constellation_charts()
