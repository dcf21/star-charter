#!/usr/bin/python3
# -*- coding: utf-8 -*-
# do_animation_proper_motion_barnards_star.py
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
Render an animation of the proper motion of Barnard's Star, which has the largest proper motion of any known star,
at 10.4 arcseconds per year. Between AD 1500 and AD 2500 it moves almost three degrees northwards through Ophiuchus,
past the stars around it, which barely move at all.

Barnard's Star is approaching the Sun, so in reality its proper motion is gradually increasing. This is not taken into
account, since StarCharter does not use radial velocities, but the error is small over the millennium shown here.
"""

from proper_motion_animation import AnimationBuilderProperMotion


class AnimationBuilderProperMotionBarnardsStar(AnimationBuilderProperMotion):
    """
    Animation of the proper motion of Barnard's Star, and of the stars around it.
    """

    def __init__(self) -> None:
        """
        Configure animation settings.
        """
        super().__init__()
        self.configure_field(ra_central=17.963, dec_central=4.7, angular_width=6, mag_min=10.5,
                             mag_max=3.5)
        self.configure_time_span(year_start=1500, year_end=2500, year_step=10)
        self.title: str = "The proper motion of Barnard's Star"
        self.output_dir: str = "output/animation_proper_motion_barnards_star"


if __name__ == "__main__":
    AnimationBuilderProperMotionBarnardsStar().run()
