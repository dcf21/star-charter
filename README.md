# StarCharter

`StarCharter` is a versatile command-line tool for producing charts of the
night sky in a wide variety of styles. Planetarium-style charts can be
generated showing the sky and local horizon as seen from any particular
location. Alternatively, charts can be generated in a star-atlas style, in
equatorial or galactic coordinates.  A wide range of configuration options are
available to allow charts to be fully customised.

`StarCharter` can show the positions of solar system objects - planets,
asteroids and comets - automatically retrieving their positions from NASA's
DE4xx series of ephemerides and from orbital elements published online.  The
tracks of these objects through the constellations can also be shown over
extended time periods.

Charts can be generated in either PNG (bitmap graphics) format for quick
viewing and use online, or in PDF/SVG/EPS (vector graphics) formats for
subsequent typesetting or editing in a vector graphics package such as Adobe
Illustrator or Inkscape.

`StarCharter` was originally developed to produce star charts for the website
[https://in-the-sky.org](https://in-the-sky.org), which is maintained by the
author.

### Example output

You can find a selection of varied examples of the output of `StarCharter`
[here](examples.md).

<img src="example_output/local_sky_202312_wide.png" alt="The sky looking south" width="800"/>

### License

This code is distributed under the Gnu General Public License Version 3. It is
© Dominic Ford 2015 - 2027.

The constellation stick figures in the directory `data/constellations` are
distributed under a [Creative Commons Attribution 4.0 International
license](https://creativecommons.org/licenses/by/4.0/) instead. See the
[README file](data/constellations/README.md) in that directory for details.

### Supported operating systems

`StarCharter` is written in C and runs in Linux, macOS, and most other
Unix-like operating systems.  A Docker container is provided to facilitate
running `StarCharter` in the widest possible range of operating systems. The
installation scripts require Python 3; these scripts download and merge various
astronomical catalogues from online sources. `StarCharter` uses `libcairo` to
produce its graphical output.

The build process requires a minimum of 4GB RAM, but once built, the software
requires much less memory. Note that Docker Desktop for MacOS imposes a default
memory limit of 2GB, which needs to be increased to build `StarCharter`
successfully.

### Build process

First make a clone of the code in this GitHub repository:

```
git clone https://github.com/dcf21/star-charter.git
```

If you wish to run `StarCharter` locally (not within a Docker container), then
you must run the shell script `setup.sh` to download the required astronomical
catalogs from online sources and to compile the software. By default, the
downloaded data includes the DE440 solar system ephemeris, star catalogues,
deep sky catalogues, and an image of the Milky Way used to shade the background
of star charts.

The total download size will be around 1 GB, and it will take around 10-15
minutes to process the downloaded files.

Once you have built `StarCharter`, you must not change its location within your
file system.  During the build process, the absolute path to the downloaded
data files is stored, and the code will be unable to find these data files if
their path changes. If you move the code, you must fully rebuild it:

```
make clean
./setup.sh
```

### Supported planetary ephemerides

`StarCharter` can fetch the positions of the planets from the following
planetary ephemerides, published by NASA JPL:

| Ephemeris | Published | Time period covered  | Download size |
|-----------|-----------|----------------------|---------------|
| DE405     | 1997      | AD 1600 to AD 2200   | 184 MB        |
| DE430     | 2013      | AD 1550 to AD 2650   | 323 MB        |
| DE431     | 2013      | 13200 BC to AD 17190 | 8.6 GB        |
| DE440     | 2020      | AD 1550 to AD 2650   | 322 MB        |
| DE441     | 2020      | 13200 BC to AD 17190 | 8.6 GB        |

By default, only the DE440 planetary ephemeris is downloaded and used, as this
is best suited for most purposes.

If you wish to download and use other ephemerides, you need to specify this
when you set up `StarCharter` with the `setup.sh` script. You should either
supply the command-line argument `--ephemeris xxx`, where `xxx` is the DE
number of the required ephemeris, or use the argument `--all-ephemerides` to
download all the ephemerides. For example:

```bash
./setup.sh --ephemeris 441
./setup.sh --all-ephemerides
```

The total download size will range between 1 GB for the default ephemeris, or
12 GB to download all ephemerides.

Note that you must also specify which DE4xx planetary ephemeris to use each
time you run `starchart.bin` using the `--use_de` command-line argument
described below (default: DE440).

### Docker container

If you would rather run `StarCharter` within a Docker container, then a
`Dockerfile` is provided to build such a container.  This automatically
installs all the software's dependencies within the containerised environment
to make the build process as simple as possible. Additionally, a
`docker-compose` script is provided, which automatically builds a selection of
example star charts.

To build the `StarCharter` container (this takes 15 minutes):

```
docker compose build
```

To generate a selection of example charts, which are placed in the directory
`examples/output`:

```
docker compose run star-charter
```

To make other star charts, open a shell within the Docker container as follows:

```
docker run -it star-charter:v11 /bin/bash
```

## Generating your own star charts

The settings for each star chart are specified in a configuration file, where
options are specified in the format

```
<option_name>=<option_value>
```

The available options include which portion of the sky should be charted, what
labels should be placed on the chart, colours, etc. There is a complete list of
all the available configuration options below.

The directory `examples` within this repository contains numerous example
configuration files; a good starting point is to try generating one of these,
for example:

```
cd examples
../bin/starchart.bin orion.sch
```

This will generate a set of PNG charts of the constellation Orion in the
`output` directory, with a variety of labelling schemes.


The example configuration files generally follow the pattern:

```
DEFAULTS
ra_central=5.5
dec_central=4.0
angular_width=29.0
mag_min=7
width=15.0
....

CHART
... more settings
output_filename=output/demo_1.png

CHART
... more settings
output_filename=output/demo_2.png

```

Settings are arranged in blocks which are headed by the words `DEFAULTS` or
`CHART`. Settings in a `DEFAULTS` block do not themselves produce a star chart,
but change the default settings which are applied to all subsequent charts.
Settings in a `CHART` block relate to a specific chart that is to be rendered,
and do not affect any subsequent charts which may be rendered later in the same
configuration file.

This makes it as easy as possible to render multiple charts with very similar
settings - for example, copies of the same star chart in multiple different
graphic formats.

A complete list of all the configuration settings which are recognised are
listed below under 'Configuration settings'.

## Configuration settings

The following settings can be included in a `StarCharter` configuration file:

* `alt_central` - The local altitude of the centre of the plot; degrees. This setting is only used if `coords=alt_az`.
* `angular_width` - The angular width of the star chart on the sky; degrees. Default: 25.
* `arrow` - Overlay a line or arrow over the star chart. Each label should be specified in the format `<coordinates_0>,<xpos_0>,<ypos_0>,<coordinates_1>,<xpos_1>,<ypos_1>,<head_start>,<end_start>,<colour r>,<colour g>,<colour b>,<line width>`, where `coordinates` should be `page` or `ra_dec`. If `page` is selected, then `xpos` and `ypos` are in the range 0-1; if `ra_dec` is selected then `xpos` is RA/hours and `ypos` is Dec/degs. Different coordinate systems can be used for the two ends of the line. `head_start` and `head_end` are booleans indicating whether to draw arrow heads on the two ends of the line. The colour components are in the range 0-1. To overlay multiple arrow, specify this setting multiple times within your configuration file.
* `aspect` - The aspect ratio of the star chart: i.e. the ratio height/width. Default: 1.414.
* `axis_label` - Boolean (0 or 1) indicating whether to write "Right ascension" and "Declination" on the vertical/horizontal axes. Default: 0.
* `axis_ticks_value_only` - If 1, axis labels will appear as simply "5h" or "30 deg". If 0, these labels will be preceded by alpha= or delta=
* `axis_tick_labels` - Boolean (0 or 1) indicating whether to write coordinate labels (e.g. "5h" or "30 deg") around the edges of the chart. If 0, the margins around the chart are also reduced, since they are no longer needed to hold these labels. Default: 1.
* `az_central` - The local azimuth of the centre of the plot; degrees clockwise / eastwards from north. This setting is only used if `coords=alt_az`.
* `bleed_margin` - The bleed margin around the star chart, in cm. A guide line is drawn marking the bleed margin. Default: 0.
* `cardinals` - Boolean (0 or 1) indicating whether to write the cardinal points around the edge of alt/az star charts. Default: 1.
* `chart_edge_line_col` - Colour to use when marking the edge of the chart. Default: `0,0,0`.
* `chart_edge_line_width` - Line width to use when marking the edge of the chart. Default: 2.5.
* `constellation_boundaries` - Boolean (0 or 1) indicating whether we draw constellation boundaries. Default: 1.
* `constellation_boundary_col` - Colour to use when drawing constellation boundaries
* `constellation_highlight` - Optionally, highlight the boundary of one particular constellation, identified by a three-letter abbreviation.
* `constellation_label_col` - Colour to use when writing constellation names
* `constellation_label_size` - Relative font size to use when rendering constellation names. Default: 1.
* `constellation_names` - Boolean (0 or 1) indicating whether we label the names of constellations
* `constellation_show_below_horizon` - Boolean (0 or 1) indicating whether to show constellation stick-figures beneath the horizon. Default: 0.
* `constellation_stick_col` - Colour to use when drawing constellation stick figures
* `constellation_stick_design` - Select which design of constellation stick figures we should draw. Set to either `iau` (default), `rey` or `simplified`. See <https://github.com/dcf21/constellation-stick-figures> for more information.
* `constellation_sticks_line_width` - Line width to use when drawing constellation stick figures. Default: 1.6.
* `constellation_sticks` - Boolean (0 or 1) indicating whether we draw constellation stick figures. Default: 1.
* `constellations_capitalise` - Boolean (0 or 1) indicating whether we capitalise the names of constellations. Default: 0.
* `constellations_label_shadow` - Boolean (0 or 1) indicating whether to draw a shadow behind the names of the constellations. Default: 1.
* `coords` - Select which celestial coordinate system to use when specifying the centre of the plot. Set to `ra_dec`, `galactic` or `alt_az`.
* `copyright_gap_2` - Spacing of the copyright text beneath the plot. Default: 0.
* `copyright_gap` - Spacing of the copyright text beneath the plot. Default: 0.
* `copyright` - The copyright string to write under the star chart. The sequence `\n` (a backslash followed by the letter n) starts a new line.
* `dec_central` - The declination of the centre of the plot; degrees. This setting is only used if `coords=ra_dec`.
* `draw_ephemeris` - Definitions of ephemerides to draw. Each definition should take the form of: `<bodyId>,<jdMin>,<jdMax>` (see above). To draw multiple ephemerides, specify this setting multiple times within your configuration file.
* `dso_catalogue_file` - Source file from which we get DSO catalogue. By default, a catalogue of Messier, NGC and IC objects is used. Only change this setting if you want to show custom deep-sky objects.
* `dso_cluster_col` - Colour to use when drawing star clusters. Default: `0.8,0.8,0.25`.
* `dso_display_style` - Select which style to use for deep sky objects. Set to either `coloured` or `fuzzy`. Default: `coloured`.
* `dso_galaxy_col` - Colour to use when drawing galaxies. Default: `0.75,0.15,0.15`
* `dso_label_col` - Colour to use when writing the labels for deep sky objects. Default: `0,0,0`.
* `dso_label_mag_min` - Do not label stars fainter than this magnitude limit. Default: unlimited.
* `dso_mag_min` - Only show deep-sky objects down to this faintest magnitude. Default: 14.
* `dso_mags` - Boolean (0 or 1) indicating whether we label the magnitudes of deep-sky objects. Default: 0.
* `dso_names` - Boolean (0 or 1) indicating whether we label the names of deep-sky objects. Default: 1.
* `dso_nebula_col` - Colour to use when drawing nebulae. Default: `0.25,0.75,0.25`.
* `dso_outline_col` - Colour to use when drawing the outline of deep-sky objects. Default: `0.25,0.25,0.25`.
* `dso_point_size_scaling` - Size scaling of deep-sky object symbols. Default: 1.
* `dso_symbol_key` - Boolean (0 or 1) indicating whether we include a key to the symbols used to represent deep-sky objects. Default: 1.
* `ecliptic_col` - Colour to use when drawing a line along the ecliptic. Default `0.8,0.65,0`.
* `ephemeris_arrow_col` - Colours to use when drawing ephemeris arrows drawn when `ephemeris_style` = `side_by_side_with_arrow`. If this setting is supplied multiple times, then the list of supplied colours are used in a cyclic loop for all the solar system objects to be drawn.
* `ephemeris_arrow_line_width` - Line width to use when drawing ephemerides for solar system objects. Default: 1.
* `ephemeris_arrow_shadow` - Boolean (0 or 1) indicating whether the ephemeris arrows drawn when `ephemeris_style` = `side_by_side_with_arrow` should have a shadow to make them more visible.
* `ephemeris_autoscale` - Boolean (0 or 1) indicating whether to auto-scale the star chart to contain the requested ephemerides. This overrides settings for `ra_central`, `dec_central`, `angular_width`, as well as other parameters. Run the code in debugging mode to see a list of the values assigned to all these automatically-set parameters.
* `ephemeris_col` - Colours to use when drawing ephemerides for solar system objects. If this setting is supplied multiple times, then the list of supplied colours are used in a cyclic loop for all the solar system objects to be drawn.
* `ephemeris_coords` - The coordinate system to use when drawing the tracks of planets - either `ra_dec` or `solar`. Default: `ra_dec`. If `solar` is selected, the positions of planets are shown relative to the moving Sun, whose static position is drawn at epoch `julian_date`. This is useful for showing the paths of planets close to the horizon at sunset on a range of evenings, but will give nonsense results otherwise.
* `ephemeris_epochs` - List of JD time epochs for which we should create points along each solar system ephemeris. If empty, then points are either placed at intervals specified by `ephemeris_label_interval`, or else created automatically. This list must have the same length as <ephemeris_epoch_labels>. To draw multiple epochs, specify this setting multiple times within your configuration file.
* `ephemeris_epoch_labels` - List of text labels for the points we create along each solar system ephemeris. If empty, then points are created automatically. This list must have the same length as `<ephemeris_epochs>`. To draw multiple epochs, specify this setting multiple times within your configuration file.
* `ephemeris_label_col` - Colours to use when labelling ephemerides for solar system objects. If this setting is supplied multiple times, then the list of supplied colours are used in a cyclic loop for all the solar system objects to be drawn.
* `ephemeris_label_interval` - List of the JD time step (in days) between labels along each solar system ephemeris. If this setting is supplied multiple times, then the list of supplied intervals are used in a cyclic loop for all the solar system ephemerides to be drawn. This setting is ignored if any explicit `ephemeris_epoch` values are supplied. If neither `ephemeris_epoch` nor `ephemeris_label_interval` values are supplied then labels are placed automatically.
* `ephemeris_minimum_size` - When showing the track of solar system objects, the minimum size of the markers, which normally increase in size with brightness. Supplied in units of magnitude. Default: 3.0.
* `ephemeris_resolution` - The time resolution of ephemeris tracks, in days. Default: 0.5 days. This is the spacing of the points sampled along the planet's track, not the spacing of the labels placed along it.
* `ephemeris_style` - Select the style to use when showing the tracks of solar system objects. Set to `track`, `side_by_side`, `side_by_side_with_track` or `side_by_side_with_arrow`.
* `ephemeris_table` - Boolean (0 or 1) indicating whether to include a table of the object's magnitude. Default: 0.
* `equator_col` - Colour to use when drawing a line along the equator. Default: `0.65,0,0.65`.
* `font_family` - The font family to use when rendering all text labels. Default `Ubuntu`.
* `font_size` - A normalisation factor to apply to the font size of all text. Default: 1.0.
* `galactic_b_central` - The galactic latitude of the centre of the plot; degrees. This setting is only used if `coords=galactic`.
* `galactic_l_central` - The galactic longitude of the centre of the plot; degrees. This setting is only used if `coords=galactic`.
* `galactic_plane_col` - Colour to use when drawing a line along the galactic plane.
* `galaxy_col0` - The colour to use to shade the dark parts of the map of the Milky Way.
* `galaxy_col` - The colour to use to shade the bright parts of the map of the Milky Way.
* `galaxy_map_filename` - The binary file from which to read the shaded map of the Milky Way.
* `galaxy_map_width_pixels` - The number of horizontal pixels across the shaded map of the Milky Way. Default: 2048.
* `great_circle_key` - Boolean (0 or 1) indicating whether to draw a key to the great circles under the star chart. Default: 1.
* `great_circle_line_width` - Line width to use when marking great circles on the sky (e.g. the equator and the ecliptic). Default: 2.
* `great_circle_dotted` - Boolean (0 or 1)  indicating whether to use a dotted line when tracing great circles: Default: 0.
* `grid_col` - Colour to use when drawing grid of RA/Dec (or Alt/Az, or galactic coordinate) lines. Default: `0.7,0.7,0.7`.
* `grid_coords` - Select which celestial coordinate system to trace with grid lines. Set to `ra_dec`, `galactic` or `alt_az`.
* `grid_line_density` - Multiplicative factor controlling how many grid lines we draw. Default: 1.
* `grid_line_width` - Line width to use when drawing grid lines. Default: 1.5.
* `highlight_objects` - Comma-separated list of names of objects that we must highlight.
* `horizon_cardinal_points_labels_col` - Colour to use when drawing cardinal-point labels along the horizon. Default: `0,0,0`.
* `horizon_cardinal_points_marker_col` - Colour to use when drawing cardinal-point markers along the horizon. Default: `0,0,0`.
* `horizon_cardinal_points_marker_count` - Number of cardinal-point markers to place along the horizon. Sensible values are 4, 8, 16. Default: 8.
* `horizon_cardinal_points_marker_elevate` - Boolean flag (0 or 1) indicating whether to elevate cardinal point markers to the bottom of the field of view if they fall off the bottom of the chart.
* `horizon_cardinal_points_marker_size` - Size scaling of the cardinal-point markers along the horizon. Default: 1.
* `horizon_col` - Colour to use when drawing a line around the horizon. Default: `0,0,0`.
* `horizon_graphic` - String specifying a PNG graphic that should be used for the horizon. The string should have the following comma-separated components, with defaults as shown: `filename, azimuth_central=0, angular_width=360, y_position_horizon=height/2, angular_height`. Only the filename is compulsory. For more information, see the section 'Horizon graphics' below.
* `horizon_latitude` - Terrestrial latitude for which to show the local horizon; degrees
* `horizon_longitude` - Terrestrial longitude for which to show the local horizon; degrees
* `horizon_zenith_marker_size` - Scaling factor to apply to the size of the marker used at the zenith. Default: 1.
* `horizon_zenith_col` - Colour to use for the marker at the zenith. Default: `1,1,1`.
* `julian_date` - Julian date for which to show local horizon, with which to measure alt/az, and for which to show the positions of solar system bodies. Stars are also drawn at their positions on this date, taking account of their proper motions.
* `label_constellation_highlight_only` - Boolean (0 or 1) indicating whether we only write text labels next to stars and deep sky objects which lie within the constellation selected by `constellation_highlight`. Constellation names are labelled as normal. This has no effect if no constellation is highlighted. Default: 0.
* `label_ecliptic` - Boolean (0 or 1) indicating whether to label the months along the ecliptic, showing the Sun's annual progress. Default: 0.
* `label_font_size_scaling` - Scaling factor to be applied to the font size of all star and DSO labels. Default: 1.0.
* `label_shadow` - Boolean (0 or 1) indicating whether labels may have a dark shadow drawn behind them, to make them stand out against the Milky Way. This applies to the names of constellations (if `constellations_label_shadow` is set), and to the labels on ephemeris tracks and great circles. If 0, no labels have shadows. Default: 1.
* `language` - The language used for the constellation names. Either `english` or `french`. Default: `english`.
* `mag_alpha` - The multiplicative scaling factor to apply to the radii of stars differing in magnitude by one `mag_step`. Default: 1.1727932.
* `mag_max` - Used to regulate the size of stars. A star of this magnitude is drawn with size mag_size_norm. Also, this is the brightest magnitude of star which is shown in the magnitude key below the chart. Default: chosen automatically to match the brightest stars on the chart, but never brighter than magnitude 0.
* `mag_min` - The faintest magnitude of star which we draw. Default: 6.
* `magnitude_key` - Boolean (0 or 1) indicating whether to draw a key to the magnitudes of stars under the star chart. Default: 1.
* `mag_size_maximum_permitted` - The maximum permitted radius of a star, mm. If this is exceeded, all stars are made smaller. Default: unlimited.
* `mag_size_norm` - The radius of a star of magnitude `mag_max`. Default: 1.0.
* `mag_step` - The magnitude interval between the samples shown on the magnitude key under the chart. Default: 0.5.
* `multiple_star_resolution` - The smallest separation on the page (mm) at which the components of a multiple star are drawn as separate stars. They are also kept together until they are further apart than the radius of the dot for the whole system. Until then, the system is drawn as a single star with its combined brightness; a system and its components are never drawn together. Default: 1.0.
* `maximum_dso_count` - The maximum number of deep-sky objects to draw. If this is exceeded, only the brightest objects are shown. Default: 500.
* `maximum_dso_label_count` - The maximum number of deep-sky objects which may be labelled. Default: 100.
* `maximum_star_count` - The maximum number of stars to draw. If this is exceeded, only the brightest stars are shown. Default: 1693.
* `maximum_star_label_count` - The maximum number of stars which may be labelled. Default: 1000.
* `messier_only` - Boolean (0 or 1) indicating whether we plot only Messier objects, and no other deep-sky objects. Default: 0.
* `meteor_radiant` - Specify that the radiant of a meteor shower should be marked. This should be set to a string of the form `<shower_label>,<ra_radiant/deg>,<dec_radiant/deg>`. To mark multiple shower radiants, supply this setting multiple times.
* `meteor_radiant_marker_size` - Scaling factor to apply to the size of the markers at the radiants of meteor showers. Default: 1.
* `meteor_radiant_colour` - Colour to use for the markers at the radiants of meteor showers.
* `must_label_all_dsos` - Boolean (0 or 1) indicating whether we must show all DSO text labels, even if they collide with other text.
* `must_label_brighter_than` - We must label all objects brighter than this magnitude threshold, even if there's no space on the chart. Default -10.
* `must_label_objects` - Comma-separated list of names of objects that we must label even if there's no space on the chart. Solar system objects selected with `solar_system_ids` may be identified either by their label (e.g. `Sun`) or by their ID (e.g. `P1`).
* `must_not_label_objects` - Comma-separated list of names of objects that we must not label.
* `must_show_all_ephemeris_labels` - Boolean (0 or 1) indicating whether we show all ephemeris text labels, even if they collide with other text. This also forces the display of the labels of the static solar system objects selected with `solar_system_ids`.
* `output_dpi` - The DPI resolution of the output file. Default: 200 DPI for PNG files; 72 DPI for vector graphics.
* `output_filename` - The target filename for the star chart. The file type (`svg`, `png`, `eps` or `pdf`) is inferred from the file extension.
* `photo_filename` - The filename of a PNG image to render behind the star chart. Leave blank to show no image.
* `plot_dso` - Boolean (0 or 1) indicating whether we plot any deep-sky objects. Default: 1.
* `plot_ecliptic` - Boolean (0 or 1) indicating whether to draw a line along the ecliptic. Default: 1.
* `plot_equator` - Boolean (0 or 1) indicating whether to draw a line along the equator. Default: 1.
* `plot_galactic_plane` - Boolean (0 or 1) indicating whether to draw a line along the galactic plane. Default: 1.
* `plot_galaxy_map` - Boolean (0 or 1) indicating whether to draw a shaded map of the Milky Way behind the star chart. Default: 1.
* `plot_stars` - Boolean (0 or 1) indicating whether we plot any stars. Default: 1.
* `position_angle` - The position angle of the plot - i.e. the tilt of north in degrees, counter-clockwise from up, at the centre of the plot
* `projection` - Select projection to use. Set to `stereographic` (default; maximum width 360 degrees), `flat` (a rectangular map of RA/Dec), `peters` (a rectangular map in a Peters projection), `gnomonic` (maximum width 180 degrees), `sphere` (a celestial globe viewed from the outside), `multilatitude`, or `alt_az` (a hemisphere of a sky above a location, viewed from the output).
* `ra_central` - The right ascension of the centre of the plot; hours, J2000.0.  This setting is only used if `coords=ra_dec`.
* `ra_dec_epoch` - The epoch of the equatorial (RA, Dec) coordinate grid to draw; Julian day number. Default: 2451545 (J2000.0)
* `scale_bar` - List of scale bars we should super-impose over the star chart. Each should be specified as: `<x_pos>,<y_pos>,<position_angle>,<degrees>` where <x_pos> and <y_pos> are 0-1, the position angle is a clockwise rotation in degrees, and degrees is the length of the scale bar on the sky. To draw multiple scale bars, specify this setting multiple times within your configuration file.
* `scale_bar_col` - Colour to use for scale bars. Default: `0,0,0`.
* `scale_bar_label_size` - Relative font size to use for the labels on scale bars. This is applied in addition to `label_font_size_scaling`, which scales all labels. Default: 1.
* `shade_twilight` - Boolean (0 or 1) indicating whether to shade the sky according to the altitude in the local sky at `julian_date`. Default: 0.
* `shade_near_sun` - Boolean (0 or 1) indicating whether to shade the region of sky that is close to the Sun at `julian_date`. Default: 0.
* `shade_not_observable` - Boolean (0 or 1) indicating whether to shade the region of sky that is not observable at any time of day at `julian_date`. Default: 0.
* `show_grid_lines` - Boolean (0 or 1) indicating whether we draw a grid of RA/Dec lines in background of star chart. Default: 1.
* `show_horizon` - Boolean (0 or 1) indicating whether we show the local horizon and clip objects below the horizon at `julian_date`. Default: 0.
* `show_planets_in_front_of_ground` - Boolean (0 or 1) indicating whether to show the positions of the planets, even when they are below the horizon. Default: 0.
* `show_poles` - Boolean (0 or 1) indicating whether we mark the north and south celestial poles. Default: 0.
* `show_solar_system` - Boolean (0 or 1) indicating whether we show the positions of solar system bodies at `julian_date`. Default: 0.
* `show_sun_in_front_of_ground` - Boolean (0 or 1) indicating whether to show the Sun's position, even when it is below the horizon. Default: 1.
* `show_zenith` - Boolean (0 or 1) indicating whether we mark the local zenith at `julian_date`. Default: 0.
* `solar_system_col` - The colour to use when drawing solar-system objects. If this setting is supplied multiple times, then the list of supplied colours are used in a cyclic loop for all the solar system objects to be drawn.
* `solar_system_earth_shadow_outline` - Boolean flag (0 or 1) indicating whether to draw the outlines of the Earth's umbra (solid line) and penumbra (dashed line) around the Moon (when `solar_system_moon_earth_shadow` is set). The outlines are drawn on the same scale as the Moon, which is scaled by `solar_system_sun_actual_size_scaling`. Default: 0.
* `solar_system_earth_shadow_outline_col` - The colour to use for the outlines of the Earth's umbra and penumbra. Default: 0.9,0.4,0.3.
* `solar_system_ids` - The list of the ID strings of the solar system bodies to show (e.g. `P1` for Mercury). If multiple solar system bodies are to be displayed/labelled, then specify this setting multiple times, once for each body. The number of values of <solar_system_ids> must equal the number of values of <solar_system_labels>.
* `solar_system_label_bold` - Boolean (0 or 1) indicating whether we render the text labels next to solar system objects in bold. Default: 0.
* `solar_system_label_col` - The colour to use when labelling solar-system objects. If this setting is supplied multiple times, then the list of supplied colours are used in a cyclic loop for all the solar system objects to be drawn.
* `solar_system_label_size` - Relative font size to use for the text labels next to solar system objects. This is applied in addition to `label_font_size_scaling`, which scales all labels. Default: 1.
* `solar_system_labels` - The list of labels to show next to the selected solar system bodies. If multiple solar system bodies are to be displayed/labelled, then specify this setting multiple times, once for each body. The number of values of <solar_system_ids> must equal the number of values of <solar_system_labels>.
* `solar_system_minimum_size` - When showing selected solar system bodies, the minimum size of the markers, which normally increase in size with brightness. Supplied in units of magnitude. Default: 999.
* `solar_system_moon_earthshine_intensity` - The fractional intensity of Earthshine on the Moon's unilluminated portion, compared to the illuminated Moon. Default: 0.12.
* `solar_system_moon_colour` - The colour to use to represent the illuminated portion of the Moon.
* `solar_system_moon_earth_shadow` - Boolean flag (0 or 1) indicating whether to shade the parts of the Moon's disc which lie within the Earth's umbra and penumbra, to depict lunar eclipses. Default: 0.
* `solar_system_moon_penumbra_darkness` - The opacity of the darkening applied to the parts of the Moon's disc within the Earth's penumbra (when `solar_system_moon_earth_shadow` is set), for points where the Sun is entirely hidden by the Earth. The darkening is proportional to the fraction of the Sun's disc which is hidden. Default: 0.6.
* `solar_system_moon_umbra_colour` - The colour of the parts of the Moon's disc which lie within the Earth's umbra (when `solar_system_moon_earth_shadow` is set). The colour is darkened towards the centre of the umbra. Default: 0.55,0.22,0.10.
* `solar_system_show_moon_phase` - Boolean flag (0 or 1) indicating whether to show the Moon's phase (1), or show a simple marker (0).
* `solar_system_sun_actual_size` - Boolean flag (0 or 1) indicating whether to show the Sun's actual size (true), or whether to give it a generic marker like the other planets (false). Default: 0.
* `solar_system_sun_actual_size_scaling` - Scaling factor to apply to the actual size on the Sun and Moon when drawing them at actual size and phase. Default: 1.
* `solar_system_sun_col` - The colour to use when drawing the Sun's actual size (when `solar_system_sun_actual_size` is turned on).
* `solar_system_topocentric_correction` - Boolean flag (0 or 1) indicating whether to apply topocentric correction to the positions of solar system objects, based on `horizon_latitude` and `horizon_longitude`.
* `star_allow_multiple_labels` - Boolean (0 or 1) indicating whether we allow multiple labels next to a single star. If false, we only include the highest-priority label for each object. Default: 0.
* `star_label_bold` - Boolean (0 or 1) indicating whether we render the text labels next to stars in bold. Default: 0.
* `star_label_size` - Relative font size to use for the text labels next to stars. This is applied in addition to `label_font_size_scaling`, which scales all labels. Default: 1.
* `star_bayer_labels` - Boolean (0 or 1) indicating whether we label the Bayer numbers of stars. Default: 0.
* `star_catalogue_numbers` - Boolean (0 or 1) indicating whether we label the catalogue numbers of stars. Default: 0.
* `star_catalogue` - Select the star catalogue to use when showing the catalogue numbers of stars. Set to `hipparcos`, `ybsc` or `hd`. Default: `hipparcos`.
* `star_clip_outline` - Boolean (0 or 1) indicating whether we clip a thin line around the edges of stars. This makes star clusters like M45 stand out better. Default: 0.
* `star_col` - Colour to use when drawing stars. Default: `0,0,0`.
* `star_flamsteed_labels` - Boolean (0 or 1) indicating whether we label the Flamsteed designations of stars. Default: 0.
* `star_label_col` - Colour to use when labelling stars. Default: `0,0,0`.
* `star_label_mag_min` - Do not label stars fainter than this magnitude limit. Default: unlimited.
* `star_mag_labels` - Switch indicating how the magnitudes of stars are labelled. Options are `off` (no labels), `on` (display magnitudes), `aavso` (magnitude labels in the format used by the AAVSO: in 1/10th mag increments with no decimal points; only shown for stars with -0.2 < B-V < +0.7). Default: `off`.
* `star_names` - Boolean (0 or 1) indicating whether we label the English names of stars. Default: 1.
* `star_style` - The style to use when drawing stars. Options are: `normal` (default) or `ancient` (ornate stars inspired by Johann Bayer's 1603 star atlas, Uranometria).
* `star_variable_labels` - Boolean (0 or 1) indicating whether we label the variable-star designations of stars, e.g. V337_Car. Default: 0.
* `text` - Overlay a custom text label on the star chart. Each label should be specified in the format `<coordinates>,<xpos>,<ypos>,<xalign>,<yalign>,<font_size>,<font_bold>,<font_italic>,<colour r>,<colour g>,<colour b>,<label string>`, where `coordinates` should be `page` or `ra_dec`. If `page` is selected, then `xpos` and `ypos` are in the range 0-1; if `ra_dec` is selected then `xpos` is RA/hours and `ypos` is Dec/degs. `xalign` and `yalign` are in the range -1 (left) to 1 (right), and colour components are in the range 0-1. To overlay multiple text labels, specify this setting multiple times within your configuration file.
* `time_standard` - The time standard to use when interpreting Julian day number inputs. Options are: `utc` (Coordinated Universal Time; default) or `tt` (Terrestrial Time).
* `title` - The heading to write at the top of the star chart
* `twilight_horizon_col` - The colour to use to shade twilight at the horizon. Default: `0.506,0.765,0.929`.
* `twilight_zenith_col` - The colour to use to shade twilight at the zenith. Default: `0.337,0.547,0.820`.
* `width` - The width of the star chart, in cm. Default: 16.5.
* `x_label_slant` - A slant to apply to all labels on the horizontal axes. Default: 0.
* `y_label_slant` - A slant to apply to all labels on the vertical axes. Default: 0.
* `zodiacal_only` - Select whether we plot only the zodiacal constellations. Set to `0` or `no` to plot all constellations; `1`, `yes` or `include_ophiuchus` to plot only the zodiacal constellations, counting Ophiuchus as one of them; or `exclude_ophiuchus` to plot only the 12 traditional zodiacal constellations. Default: 0.

## Specifying colours

Wherever colours are specified in the settings above, they should take the form
of 3 or 4 comma-separated RGBA components, each in the range 0-1. The alpha
component is optional, and defaults to 1 if not specified.

## Paths of solar system objects

The `draw_ephemeris` option in a configuration file can be used to draw the
path of a solar system object across the sky. The syntax is as follows:

```
draw_ephemeris = <body>,<jd_start>,<jd_end>
```

where `body` is the name of the solar system object to plot, and `jd_start` and
`jd_end` are the Julian day numbers of the beginning and end of the time period
for which the object's path should be plotted.

Recognised object names include any of the following:

* `p1`, `pmercury`, `mercury`: Mercury
* `p2`, `pvenus`, `venus`: Venus
* `p3`, `pearth`, `earth`: Earth
* `p301`, `pmoon`, `moon`: The Moon
* `p4`, `pmars`, `mars`: Mars
* `p5`, `pjupiter`, `jupiter`: Jupiter
* `p6`, `psaturn`, `saturn`: Saturn
* `p7`, `puranus`, `uranus`: Uranus
* `p8`, `pneptune`, `neptune`: Neptune
* `p9`, `ppluto`, `pluto`: Pluto
* `A<n>`: Asteroid number `n`, e.g. `A1` for Ceres, or `A4` for Vesta
* `C/1995 O1`. Comets may be referred to by their names in this format
* `1P/Halley`. Comets may be referred to by their names in this format
* `0001P`. Periodic comets may be referred to by their names in the format %4dP
* `CJ95O010`. Comets may be referred to by their Minor Planet Center designations
* `C<n>`: Comer number `n`. `n` is the line number within the file [Soft00Cmt.txt](https://www.minorplanetcenter.net/iau/Ephemerides/Comets/Soft00Cmt.txt), downloaded from the Minor Planet Center (MPC).

Note also the setting `ephemeris_autoscale`, which overrides the specified
celestial coordinates for the centre of the star chart, and the specified
angular width, and scales the star chart to automatically show the requested
ephemerides.

## Ephemeris files

When the software is installed, data files containing the orbital elements of
asteroids and comets are downloaded from the following sources:

* Asteroids, from the [Lowell Observatory](https://asteroid.lowell.edu/astorb/) website.
* Comets, from the [Minor Planet Center](https://www.minorplanetcenter.net/data) (MPC) website

The orbital elements published on these websites are typically accurate for a
few years either side of the epoch when they were downloaded, but will give
erroneous positions outside this time range due to orbital perturbations. The
exact timescale for orbital perturbation is unique to each object, depending on
its proximity to sources of perturbation - in particular, Jupiter.

If a high degree of accuracy is required over a longer time span, the software
supports the use of multiple orbital element files downloaded at different
epochs. These should be placed in a directory `~/astorb_archive/` in the user's
home directory; they should match the following wildcards:

* `~/astorb_archive/astorb_*.dat`
* `~/astorb_archive/Soft00Cmt_*.dat*`

The software automatically reads the epoch specified within each data file and
for each query will choose the two data files that are closest before and after
the requested epoch. The predicted positions from the two data files are
linearly interpolated to ensure that the output ephemerides are always
continuous and differentiable.

## Horizon graphics

To add a horizon image to your sky charts, you should use the `horizon_graphic`
configuration setting. By default, this repository contains a single sample
horizon image of a rendered desert landscape. You can alternatively supply your
own image, which should take the form of a PNG image with transparent pixels
covering the sky. Rectilinear coordinates are used, with azimuth varying
horizontally and altitude varying vertically; note that this is a very
distorted projection in which pixels do not represent equal sky areas. 

The `horizon_graphic` configuration setting can be specified multiple times to
overlay multiple horizon graphics and create a multi-layer horizon.  Each
string should have the following comma-separated components, with defaults as
shown:

`filename, azimuth_central=0, angular_width=360, y_position_horizon=height/2, angular_height`.

Only the filename is compulsory. The fields have the following meanings:

* `filename` - The file path to the PNG file containing the horizon graphic.
* `azimuth_central` - The azimuth, in degrees east of north, where the centre point of the horizon graphic should be aligned.
* `angular_width` - The number of degrees of azimuth spanned by the horizon graphic (horizontally). The default value of 360 degrees causes the image to be wrapped around the whole horizon.
* `y_position_horizon` - The vertical pixel position within the image that should be placed on the horizon, at an altitude of zero degrees.
* `angular_height` - The number of degrees of altitude spanned by the horizon graphic (vertically). By default, this is calculated from the aspect ratio and angular width of the image, assuming the pixels at the centre of the image to be square. So, if the image is twice as wide as it is high, and the angular width is 360 degrees, its angular height will be 180 degrees.

## Change history

**Version 11.0** (1 September 2026) - Added renderer for drawing stars in the style of an ancient star atlas.

**Version 10.0** (6 June 2026) - Switched default ephemeris from DE430 to DE440. Add support for horizon graphics.

**Version 9.0** (10 Nov 2025) - Allow colours to have alpha components. Support using multiple files of asteroid / comet orbital elements at different epochs.

**Version 8.0** (23 Feb 2025) - Improve examples and documentation.

**Version 7.0** (7 Jan 2025) - Added further new configuration options.

**Version 6.0** (26 Aug 2024) - Removed external dependency on [ephemerisCompute](https://github.com/dcf21/ephemeris-compute-de430) to show the positions of solar system objects. This can now be done natively by `StarCharter`.

**Version 5.0** (24 Aug 2024) - Added a huge array of new configuration options. The default projection has been changed to `stereographic`, which can display fields of view as wide as 360 degrees. A new option for the setting `coords` - `alt_az` - allows the local sky to be drawn for a particular location.

**Version 4.0** (16 Oct 2022) - Bugfix release.

**Version 3.0** (14 Dec 2021) - Initial public release.

## Author

This code was developed by Dominic Ford
[https://dcford.org.uk](https://dcford.org.uk). It is distributed under the Gnu
General Public License V3.
