#!/usr/bin/python3
# -*- coding: utf-8 -*-
# do_animation_midday_meridian_tt.py

"""
Render an animation of the position of the Sun on the prime meridian at midday (local mean time; TT) on 1 January
over time.

The TT time system uses days of a fixed length of exactly 86400 seconds, with no leap seconds inserted to account for
the variable rate of rotation of the Earth. For dates many centuries in the past, this means that midday TT differs
from noon (when the Sun is highest in the sky) by many hours. Consequently, the Sun does not appear due south.

For future dates, the rotation of the Earth is unknown, and a constant value is assumed for Delta-T. This means that
there is no drift between the TT time system and the rotation of the Earth.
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
            "time_standard": "tt"
        }

        # Preserve the date of the year
        self.preserve_day_of_year = True

        # Chart title
        self.title = "The prime meridian at 12:00 TT"

        # Target directory
        self.output_dir: str = "output/animation_1_jan_midday_meridian_tt"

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
