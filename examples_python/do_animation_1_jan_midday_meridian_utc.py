#!/usr/bin/python3
# -*- coding: utf-8 -*-
# do_animation_midday_meridian_utc.py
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
Render an animation of the position of the Sun on the prime meridian at midday (local mean time; UTC) on 1 January
over time.

The UTC time system follows the rotation of the Earth, and so the Sun remains almost exactly due south at midday on
dates in the far past and future. However, in historical times when the Julian calendar was in use, the equinoxes and
solstices fell on different days of the year, meaning that the altitude of the Sun on 1 Jan changes over time.
"""

from typing import List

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

        # Preserve the date of the year
        self.preserve_day_of_year = True

        # Chart title
        self.title = "The prime meridian at 12:00 UTC"

        # Target directory
        self.output_dir: str = "output/animation_1_jan_midday_meridian_utc"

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
