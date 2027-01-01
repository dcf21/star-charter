# -*- coding: utf-8 -*-
# proper_motion_animation.py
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
A template for animations which show stars moving across the sky with their proper motions, over many centuries or
millennia. Each animation shows a fixed region of sky against a fixed RA/Dec grid for epoch J2000.0, so that the
precession of the equinoxes does not obscure the motions of the stars themselves. The constellation stick figures
move with the stars which define them.

Stars are moved along great circles at constant angular rates. Radial velocities are not taken into account, so over
very long time spans the motions of nearby stars become less accurate, as their distances from the Sun change.

This module is imported by the scripts <do_animation_proper_motion_*.py>, which each configure the region of sky and
time span to show. It is not named <do_*.py>, since it does not produce an animation of its own when run by
<do_all.sh>.
"""

from typing import Dict, List, Union

import chart_templates
from chart_render import AnimationBuilder
from dcf_ast import julian_day


class AnimationBuilderProperMotion(AnimationBuilder):
    """
    Template for animations showing the proper motions of the stars in a fixed region of sky. Subclasses should call
    <configure_field> and <configure_time_span>, and set <self.title> and <self.output_dir>.
    """

    def __init__(self) -> None:
        """
        Configure the animation settings which are common to all proper-motion animations.
        """
        super().__init__()

        self.chart_settings: Dict[str, Union[str, float, int]] = {
            **chart_templates.chart_template,
            "coords": "ra_dec",
            "projection": "stereographic",
            "width": 16.0,
            "aspect": 0.75,
            "font_size": 1.0,
            # Keep the RA/Dec grid fixed at J2000.0, so that only the stars move
            "ra_dec_epoch": self.j2000,
            # Interpret dates as TT, to avoid extrapolating Delta-T to dates far from the present
            "time_standard": "tt",
            "constellation_boundaries": 1,
            "constellation_sticks": 1,
            "constellation_names": 1,
            "star_names": 1,
            "star_catalogue_numbers": 0,
            "maximum_star_label_count": 12,
            "show_horizon": 0,
            "show_zenith": 0,
            "shade_twilight": 0,
            "shade_not_observable": 0,
            "show_solar_system": 0,
            "plot_ecliptic": 0,
            "plot_galactic_plane": 0,
            "plot_equator": 1,
            "plot_dso": 0,
            "plot_galaxy_map": 1,
            "dso_symbol_key": 0,
            "great_circle_key": 0,
            "magnitude_key": 1,
        }

        # Use the pastel colour scheme
        self.colour_scheme: str = 'pastel'

        # Step through calendar years, so that each frame's title shows a round number of years
        self.preserve_day_of_year: bool = True

    def configure_field(self, ra_central: float, dec_central: float, angular_width: float,
                        mag_min: float, mag_max: float) -> None:
        """
        Set the region of sky to show in this animation.

        :param ra_central:
            The right ascension of the centre of the chart; hours; J2000.0.
        :param dec_central:
            The declination of the centre of the chart; degrees; J2000.0.
        :param angular_width:
            The angular width of the chart; degrees.
        :param mag_min:
            The magnitude of the faintest stars to show.
        :param mag_max:
            The magnitude at the bright end of the scale used to size the stars. This is fixed for the whole animation;
            otherwise StarCharter sets it from the brightest star in each frame, and all the stars change size
            whenever a bright star enters or leaves the field. Stars brighter than this are drawn larger still.
        :return:
            None
        """
        self.chart_settings.update({
            "ra_central": ra_central,
            "dec_central": dec_central,
            "angular_width": angular_width,
            "mag_min": mag_min,
            "mag_max": mag_max,
        })

    def configure_time_span(self, year_start: int, year_end: int, year_step: int) -> None:
        """
        Set the span of time to cover in this animation. Each frame shows the sky at midday on 1 January.

        :param year_start:
            The year of the first frame of the animation.
        :param year_end:
            The year of the last frame of the animation.
        :param year_step:
            The number of years between consecutive frames.
        :return:
            None
        """
        self.epoch_start: float = julian_day(year_start, 1, 1, 12, 0, 0)
        self.epoch_end: float = julian_day(year_end, 1, 1, 12, 0, 0)
        self.epoch_step: float = year_step * self.julian_year

    def create_animation(self) -> None:
        """
        Render a sequence of animation frames.

        :return:
            None
        """
        jd_list: List[float] = self.jd_raster()
        self.renderer.render_animation({
            'julian_date': jd_list,
            'title': [self.title_with_year(jd=x) for x in jd_list]
        })

    def run(self) -> None:
        """
        Configure the renderer and render the animation.

        :return:
            None
        """
        self.create_renderer()
        self.create_animation()
