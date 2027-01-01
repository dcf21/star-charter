#!/usr/bin/python3
# -*- coding: utf-8 -*-
# do_animation_solstice_midday_meridian_utc.py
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
Render an animation of the position of the Sun on the prime meridian at midday (local mean time; UTC) on the winter
solstice over time.

The altitude of the Sun changes very slightly over time, due to variation in the inclination of the ecliptic.

The constellation in which the Sun falls on the winter solstice changes over time due to the precession of the
equinoxes.
"""

from typing import List

from dcf_ast import julian_day
from do_animation_ra_dec_grid_j2000 import AnimationBuilderJ2000


class AnimationBuilderMiddayMeridian(AnimationBuilderJ2000):
    def __init__(self) -> None:
        """
        Configure animation settings.
        """
        super().__init__()

        self.chart_settings = {
            **self.chart_settings,
            "az_central": 180,  # Face south
            "show_solar_system": 1,
            "solar_system_ids": "sun",
            "solar_system_labels": "Sun",
            "solar_system_col": "1,0,1",
            "solar_system_label_size": 1.5,
            "solar_system_label_bold": 1,
            "must_show_all_ephemeris_labels": 1,  # Always show the Sun's label, even if it collides
            "time_standard": "utc"
        }
        self.epoch_start: float = julian_day(-3000, 12, 21, 12, 0, 0)
        self.epoch_step: float = 100 * self.tropical_year

        # Chart title
        self.title = "The prime meridian at 12:00 UTC on the winter solstice"

        # Target directory
        self.output_dir: str = "output/animation_solstice_midday_meridian_utc"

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
    a: AnimationBuilderMiddayMeridian = AnimationBuilderMiddayMeridian()
    a.create_renderer()
    a.create_animation()
