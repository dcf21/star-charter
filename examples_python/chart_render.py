# -*- coding: utf-8 -*-
# chart_render.py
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
Class to render charts using StarCharter.
"""

import io
import logging
import os
import numpy as np
import subprocess
import sys

from math import floor
from typing import Dict, Final, List, Optional, Tuple, Union

from dcf_ast import inv_julian_day, julian_day, month_name
import chart_templates


class ChartRender:
    """
    Class to conveniently render charts from Python using StarCharter. Chart settings are collected into a Python
    dictionary, which are then passed to the StarCharter binary. They can also be dumped to a configuration file
    for manual editing and checking.
    """

    def __init__(self) -> None:
        """
        Create a new chart renderer, with an empty set of chart settings.
        """

        # Configure sensible logging defaults
        logging.basicConfig(level=logging.INFO,
                            stream=sys.stdout,
                            format='[%(asctime)s] %(levelname)s:%(filename)s:%(message)s',
                            datefmt='%d/%m/%Y %H:%M:%S')

        # Path to the StarCharter binary
        this_path: str = os.path.split(os.path.abspath(__file__))[0]
        self.starchart_binary: str = os.path.join(this_path, "../bin/starchart.bin")

        # Additional command-line arguments to pass to the StarCharter binary
        self.starchart_additional_arguments: List[str] = []

        # Dictionary of chart settings
        self.settings: Dict[str, Union[str, float, int]] = {}

        # List of chart settings which will have multiple values
        self.settings_multivalued: List[Tuple[str, Union[str, float, int]]] = []

        # List of filenames for this chart (which may be in a variety of graphical formats)
        self.output_filenames: List[str] = []

        # When true, we dump a copy of the configuration file used to generate the chart
        self.output_config_file: bool = False

    def configure(self, settings: Dict[str, Union[str, float, int]]) -> None:
        """
        Apply single-valued settings to this star chart

        :param settings:
            Dictionary of single-valued settings to apply to this star chart.
        :return:
            None
        """

        self.settings = {
            **self.settings, **settings
        }

    def configure_multivalued(self, settings: Dict[str, Union[str, float, int]]) -> None:
        """
        Apply multivalued settings to this star chart

        :param settings:
            Dictionary of multivalued settings to apply to this star chart.
        :return:
            None
        """

        for key in sorted(settings.keys()):
            value = settings[key]
            self.settings_multivalued.append((key, value))

    def configure_multivalued_from_list(self, settings: List[Tuple[str, Union[str, float, int]]]) -> None:
        """
        Apply multivalued settings to this star chart

        :param settings:
            List of multivalued settings to apply to this star chart.
        :return:
            None
        """

        self.settings_multivalued.extend(settings)

    def set_output_filename(self, output_filename: str) -> None:
        """
        Set the filename of graphical output we are to produce.

        :param output_filename:
            The filename of a chart we should produce.
        :return:
            None
        """

        self.output_filenames.append(output_filename)

    def write_config(self, output_filename: str) -> str:
        """
        Write a configuration file for StarCharter.

        :param output_filename:
            Filename of the chart we are to produce
        :return:
            Configuration file string
        """

        with io.StringIO() as output:
            # Start list of CHART settings
            output.write("CHART\n")

            # Output single-valued settings
            for key in sorted(self.settings.keys()):
                value = self.settings[key]
                if value is not None:
                    output.write("{key}={value}\n".format(key=key, value=value))

            # Output multi-valued settings
            for row in self.settings_multivalued:
                key, value = row
                if value is not None:
                    output.write("{key}={value}\n".format(key=key, value=value))

            # Set output filename
            output.write("output_filename={value}\n".format(value=output_filename))

            # Return configuration text
            return output.getvalue()

    def dump_config(self, output_filename: str = "debug.sch") -> None:
        """
        Dump a copy of the StarCharter configuration file to a file on disk.

        :param output_filename:
            The filename for the output configuration dump.
        :return:
            None
        """

        with open(output_filename, "wt") as output:
            output.write(self.write_config(output_filename))

    def render_file(self, output_filename: str) -> None:
        """
        Run StarCharter to render the requested charts.

        :param output_filename:
            The filename of the graphical output file to produce (its extension determines the graphical format).
        :return:
            None
        """

        # If requested, dump a copy of the configuration file used to make the chart
        if self.output_config_file:
            self.dump_config(output_filename="{}.cfg".format(output_filename))

        # Generate star chart
        my_env = os.environ.copy()
        my_env["OMP_NUM_THREADS"] = "1"
        process = subprocess.Popen([self.starchart_binary] + self.starchart_additional_arguments,
                                   env=my_env,
                                   stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        sc_output: tuple = process.communicate(
            input=bytes(self.write_config(output_filename=output_filename).encode('utf-8')))
        sc_return_code: int = process.returncode
        sc_stdout: str = sc_output[0].decode("utf-8").strip()
        sc_stderr: str = sc_output[1].decode("utf-8").strip()

        # Return output messages from StarCharter
        if sc_return_code != 0:
            logging.error("StarCharter returned exit code: <{:d}>".format(sc_return_code))
        if sc_stdout:
            logging.info("StarCharter returned stdout: <{}>".format(sc_stdout))
        if sc_stderr:
            logging.info("StarCharter returned stderr: <{}>".format(sc_stderr))

    def render_all(self) -> None:
        """
        Run StarCharter to render all requested charts.

        :return:
            None
        """

        # Generate all the requested output image files
        for output_filename in self.output_filenames:
            self.render_file(output_filename=output_filename)


class AnimationRender(ChartRender):
    """
    Class to conveniently render animated sequences of charts using StarCharter. Settings which are to remain constant
    throughout the animation are collected into the dictionary <self.settings> used by the ChartRender class. The new
    <render_animation> method takes a dictionary of settings which should vary between the frames of the animations.
    Each setting should be specified as a list of values - one for each frame of the animation.
    """

    def render_animation(self, setting_time_sequence: Dict[str, list]) -> None:
        """
        Run StarCharter to render the animation.

        :param setting_time_sequence:
            The dictionary of settings to be varied in the animation. Each setting should have a list of values with a
            consistent length, one for each frame.
        :return:
            None
        """

        # Work out how many frames the animation should have
        frame_count: Optional[int] = None

        for key, value in setting_time_sequence.items():
            assert isinstance(value, list)
            if frame_count is None:
                frame_count = len(value)
            else:
                assert frame_count == len(value), (
                    "Inconsistent number of frames requested in animation ({:d} vs {:d})".format(frame_count,
                                                                                                 len(value)))

        assert frame_count is not None, "Animation has zero frames (no settings are configured to vary)."

        # List of filenames of frames
        frame_filenames: List[List[str]] = [[] for i in range(len(self.output_filenames))]

        # Loop over the frames
        for i in range(frame_count):
            # Configure frame
            for key, value in setting_time_sequence.items():
                self.configure(settings={key: value[i]})

            # Generate frame
            for index, output_stub in enumerate(self.output_filenames):
                output_filename: str = "{0:s}_{1:06d}.png".format(output_stub, i)
                frame_filenames[index].append(output_filename)
                self.render_file(output_filename=output_filename)

        # Generate animations using ImageMagick
        for index, output_stub in enumerate(self.output_filenames):
            output_filename: str = "{0:s}.gif".format(output_stub)
            cmd: str = "convert -background white -alpha remove -alpha off -delay 12 -loop 0 {} {}".format(
                " ".join(frame_filenames[index]), output_filename
            )
            os.system(cmd)


class AnimationBuilder:
    """
    Class which provides a template for the code needed to animate how the sky changes over time. Methods are provided
    to generate a sequence of timestamps for the frames of the animations, and to render title strings for each frame
    containing the date and time.
    """

    def __init__(self) -> None:
        """
        Configure animation settings.
        """

        # Global StarCharter settings to apply to all the frames of the animation
        self.chart_settings: Dict[str, Union[str, float, int]] = {}

        # Constants that make it easy to specify common time intervals
        self.j2000: Final[float] = julian_day(2000, 1, 1, 0, 0, 0)
        self.julian_year: Final[float] = 365.25
        self.gregorian_year: Final[float] = 365.2425
        self.tropical_year: Final[float] = 365.24219
        self.sidereal_year: Final[float] = 365.256363

        # Time span of animation
        # (interpreted as either UTC or TT, depending on the <time_standard> setting in StarCharter)
        self.epoch_start: float = julian_day(-3000, 1, 1, 12, 0, 0)
        self.epoch_end: float = julian_day(4000, 1, 1, 12, 0, 0)
        self.epoch_step: float = 100 * self.julian_year
        self.preserve_time_of_day: bool = True
        self.preserve_day_of_year: bool = False

        # Colour scheme
        self.colour_scheme: str = 'dark'

        # Target directory
        self.output_dir: str = "output/animation_first_point_aries"

        # Title to place at the top of the animation
        self.title: str = "Untitled animation"

        # Switch to generate the scripts used to make each animation frame, for debugging purposes
        self.output_config_files: bool = False

        # Variables which are populated later
        self.renderer: Optional[AnimationRender] = None

    def jd_raster(self) -> List[float]:
        """
        Create a raster of JD timestamps for each of the frames in the animation
        (output is interpreted as either UTC or TT, depending on the <time_standard> setting in StarCharter)
        """
        if self.preserve_day_of_year:
            # Produce a raster of JD timestamps on the same time/date of each year
            year_0, month_0, day_0, hour_0, min_0, sec_0 = inv_julian_day(jd=self.epoch_start)
            year_1, month_1, day_1, hour_1, min_1, sec_1 = inv_julian_day(jd=self.epoch_end)
            year_step: Final[int] = int(max(1, round(self.epoch_step / self.julian_year)))
            return [
                julian_day(year=year, month=month_0, day=day_0, hour=hour_0, minute=min_0, sec=sec_0)
                for year in range(year_0, year_1 + 1, year_step)
            ]
        elif self.preserve_time_of_day:
            # Produce a raster of JD timestamps, preserving the time of day from <self.epoch_start>
            day_fraction: float = self.epoch_start % 1
            return [
                floor(x) + day_fraction
                for x in np.arange(self.epoch_start, self.epoch_end, self.epoch_step)
            ]
        else:
            # Produce a raster of JD timestamps, at fixed time step, with no constraint on preserving time/date
            return list(np.arange(self.epoch_start, self.epoch_end, self.epoch_step))

    def year_string(self, year: int) -> str:
        """
        Render a year number for an animation frame title, in a format whose width is constant across all the frames
        of the animation.

        Titles are centred, so their width must not change from one frame to the next, or they jitter. Digits in the
        default Ubuntu font all have the same width, so years are zero-padded to at least four digits, or to the
        number of digits in the widest year of the animation, if more. Negative years use a true minus sign (U+2212),
        which is also the width of a digit. If the animation spans year zero, then non-negative years are given a
        plus sign, which is the same width again (ISO 8601 expanded style).

        :param year:
            The year number to render.
        :return:
            The year, as a string.
        """
        year_start: int = inv_julian_day(jd=self.epoch_start)[0]
        year_end: int = inv_julian_day(jd=self.epoch_end)[0]
        digits: int = max(4, len(str(abs(year_start))), len(str(abs(year_end))))

        spans_year_zero: bool = year_start < 0 <= year_end
        if year < 0:
            sign: str = "\u2212"
        elif spans_year_zero:
            sign = "+"
        else:
            sign = ""

        return "{:s}{:0{:d}d}".format(sign, abs(year), digits)

    def title_with_date(self, jd: float) -> str:
        """
        Render a title for each animation frame, with the date appended.

        :param jd:
            The Julian date of the animation frame.
        :return:
            The title string for the animation frame.
        """
        calendar_date: Tuple[int, int, int, int, int, float] = inv_julian_day(jd=jd)
        return "{:s} on {:d} {:s} {:s}".format(self.title, calendar_date[2], month_name[calendar_date[1] - 1],
                                               self.year_string(year=calendar_date[0]))

    def title_with_year(self, jd: float) -> str:
        """
        Render a title for each animation frame, with the year appended.

        :param jd:
            The Julian date of the animation frame.
        :return:
            The title string for the animation frame.
        """
        return "{:s} in {:s}".format(self.title, self.year_string(year=inv_julian_day(jd=jd)[0]))

    def create_renderer(self) -> None:
        """
        Create an AnimationRender instance to render this animation and configure it.
        """
        # Create output directory
        os.system("mkdir -p {}".format(self.output_dir))

        # Render charts
        self.renderer = AnimationRender()
        assert self.renderer is not None
        self.renderer.configure(settings=chart_templates.colour_schemes[self.colour_scheme]['global_settings'])
        self.renderer.configure(settings=self.chart_settings)
        self.renderer.set_output_filename(output_filename='{}/frame'.format(self.output_dir))

        # Activate debugging on request
        self.renderer.output_config_file = self.output_config_files

        # Use the DE441 ephemeris, since we are covering a large range of years
        self.renderer.starchart_additional_arguments.extend(["--use_de", "441"])

    def create_animation(self) -> None:
        """
        Render a sequence of animation frames.
        """
        assert NotImplementedError
