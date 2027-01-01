#!/usr/bin/python3
# -*- coding: utf-8 -*-
# do_animation_ephemeris_ra_dec_epoch.py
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
Render the path of the planet Venus in the year 3094 BC (== -3093) against a grid of RA/Dec coordinates. The animation
shows how the RA/Dec grid moves as the epoch of the RA/Dec coordinates changes.

This is not scientifically of much interest, but since the code that autoscales the chart works in the epoch of the
RA/Dec grid, this checks that the autoscaling behaves sensibly as the epoch of the grid changes.
"""

from typing import Dict, Final, List, Union

import chart_templates
from chart_render import AnimationBuilder
from dcf_ast import julian_day


class AnimationBuilderEphemerisEpoch(AnimationBuilder):
    def __init__(self) -> None:
        """
        Configure animation settings.
        """
        super().__init__()

        epoch_year: Final[int] = -3093
        epoch_ephemeris_start: Final[float] = 591522.13
        epoch_ephemeris_end: Final[float] = 591707.13

        self.chart_settings: Dict[str, Union[str, float, int]] = {
            **chart_templates.chart_template,
            "grid_coords": "ra_dec",
            "width": 18.0,
            "aspect": 0.5,
            "projection": "flat",
            "show_grid_lines": 1,
            "mag_min": 4,
            "dso_mag_min": 4,
            "dso_names": 0,
            "constellation_sticks": 1,
            "constellation_boundaries": 1,
            "constellation_names": 1,
            "star_names": 0,
            "plot_galaxy_map": 1,
            "ephemeris_autoscale": 1,
            "plot_equator": 1,
            "plot_ecliptic": 1,
            "plot_galactic_plane": 1,
            "draw_ephemeris": "P2,{start:.6f},{end:.6f}".format(start=epoch_ephemeris_start, end=epoch_ephemeris_end),
            "must_show_all_ephemeris_labels": 1,
            "label_ecliptic": 1,
        }

        # Time span of animation
        self.epoch_start: float = julian_day(-3000, 1, 1, 12, 0, 0)
        self.epoch_end: float = julian_day(4000, 1, 1, 12, 0, 0)
        self.epoch_step: float = 100 * self.julian_year
        self.preserve_time_of_day: bool = True

        # Colour scheme
        self.colour_scheme: str = 'dark'

        # Target directory
        self.output_dir: str = "output/animation_ephemeris_ra_dec_epoch"

        # Title to place at the top of the animation
        self.title: str = "The path of Venus in {}. RA/Dec for equninoxes".format(epoch_year)

    def create_animation(self) -> None:
        """
        Render a sequence of animation frames.
        """
        jd_list: List[float] = self.jd_raster()
        self.renderer.render_animation({
            'julian_date': jd_list,
            'ra_dec_epoch': jd_list,
            'title': [self.title_with_date(jd=x) for x in jd_list]
        })


if __name__ == "__main__":
    a: AnimationBuilderEphemerisEpoch = AnimationBuilderEphemerisEpoch()
    a.create_renderer()
    a.create_animation()
