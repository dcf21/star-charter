#!/usr/bin/python3
# -*- coding: utf-8 -*-
# do_animation_ra_dec_grid_epoch.py

"""
Render an animation of a grid of RA/Dec epoch coordinates at midday (local mean time; UTC) on 1 January over time.

This shows the changing position of the north celestial pole among the constellations, close to the star Polaris around
the year 2000, but distant from Polaris in the far past and future.
"""

from typing import List

from do_animation_ra_dec_grid_j2000 import AnimationBuilderJ2000


class AnimationBuilderEpoch(AnimationBuilderJ2000):
    def __init__(self) -> None:
        """
        Configure animation settings.
        """
        super().__init__()

        # Chart title
        self.title = "Grid of RA/Dec for epoch"

        # Target directory
        self.output_dir: str = "output/animation_ra_dec_grid_epoch"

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
    a: AnimationBuilderEpoch = AnimationBuilderEpoch()
    a.create_renderer()
    a.create_animation()
