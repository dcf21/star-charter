#!/usr/bin/python3
# -*- coding: utf-8 -*-
# do_animation_proper_motion_orion.py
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
Render an animation of the proper motions of the stars in Orion, from 100,000 BC to AD 100,000.

Most of the bright stars of Orion are distant, luminous stars, several hundred light years away, so their proper
motions are tiny: Rigel and the belt stars move by only a few arcminutes over this two-hundred-millennium span, and
even Betelgeuse moves by less than two degrees. Orion's shape is therefore very long-lived, while some fainter,
nearer stars in the field, such as Tabit (pi3 Orionis), move much further.
"""

from proper_motion_animation import AnimationBuilderProperMotion


class AnimationBuilderProperMotionOrion(AnimationBuilderProperMotion):
    """
    Animation of the proper motions of the stars in Orion.
    """

    def __init__(self) -> None:
        """
        Configure animation settings.
        """
        super().__init__()
        self.configure_field(ra_central=5.6, dec_central=3.0, angular_width=45, mag_min=6,
                             mag_max=0.0)
        self.configure_time_span(year_start=-100000, year_end=100000, year_step=2000)
        self.title: str = "The proper motions of the stars of Orion"
        self.output_dir: str = "output/animation_proper_motion_orion"


if __name__ == "__main__":
    AnimationBuilderProperMotionOrion().run()
