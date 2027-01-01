#!/usr/bin/python3
# -*- coding: utf-8 -*-
# do_animation_proper_motion_centaurus.py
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
Render an animation of the proper motions of the stars in Centaurus, from 8000 BC to AD 12,000.

Alpha Centauri, the nearest star system to the Sun, has a proper motion of 3.7 arcseconds per year, and moves about
twenty degrees westwards over this twenty-millennium span, passing its neighbour Hadar (beta Centauri). Menkent (theta
Centauri) also moves appreciably, by about four degrees, while Hadar, a distant giant, barely moves.

Alpha Centauri is approaching the Sun, so in reality its proper motion is gradually increasing. This is not taken
into account, since StarCharter does not use radial velocities.
"""

from proper_motion_animation import AnimationBuilderProperMotion


class AnimationBuilderProperMotionCentaurus(AnimationBuilderProperMotion):
    """
    Animation of the proper motions of the stars in Centaurus.
    """

    def __init__(self) -> None:
        """
        Configure animation settings.
        """
        super().__init__()
        self.configure_field(ra_central=14.0, dec_central=-50.0, angular_width=50, mag_min=5.5,
                             mag_max=-0.5)
        self.configure_time_span(year_start=-8000, year_end=12000, year_step=200)
        self.title: str = "The proper motions of the stars of Centaurus"
        self.output_dir: str = "output/animation_proper_motion_centaurus"


if __name__ == "__main__":
    AnimationBuilderProperMotionCentaurus().run()
