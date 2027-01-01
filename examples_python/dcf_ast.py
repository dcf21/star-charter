# -*- coding: utf-8 -*-
# dcf_ast.py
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
Various astronomical helper functions
"""

from math import asin, atan2, floor, fmod, pi, sin, cos
from typing import Final, Sequence, Tuple, Union

# The day of the year on which each month begins
month_day: Final[Sequence[int]] = (0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334, 999)

# The three-letter names of each month of the year
month_name: Final[Sequence[str]] = ("Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec")

# The full names of each month of the year
month_name_full: Final[Sequence[str]] = ("January", "February", "March", "April", "May", "June",
                                         "July", "August", "September", "October", "November", "December")

# Directions in azimuth
directions_abbrev: Final[Sequence[str]] = ("N", "NNE", "NE", "ENE", "E", "ESE", "SE", "SSE",
                                           "S", "SSW", "SW", "WSW", "W", "WNW", "NW", "NNW")

directions_full: Final[Sequence[str]] = ("north", "north-north-east", "north-east", "east-north-east",
                                         "east", "east-south-east", "south-east", "south-south-east",
                                         "south", "south-south-west", "south-west", "west-south-west",
                                         "west", "west-north-west", "north-west", "north-north-west")


def julian_day(year: int, month: int, day: int,
               hour: int = 0, minute: Union[int, float] = 0, sec: float = 0) -> float:
    """
    Convert a calendar date into a Julian Date.

    :param year:
        Integer year number.
    :param month:
        Integer month number (1-12)
    :param day:
        Integer day of month (1-31)
    :param hour:
        Integer hour of day (0-23)
    :param minute:
        Integer minutes past the hour (0-59)
    :param sec:
        Floating point seconds past minute (0-60)
    :return:
        float Julian date
    """
    last_julian: float = 17520902.0
    first_gregorian: float = 17520914.0  # British changeover date is chosen for consistency with <julianDate.c>
    req_date: float = 10000.0 * year + 100 * month + day

    if month <= 2:
        month += 12
        year -= 1

    if req_date <= last_julian:
        b: float = -2 + floor((year + 4716) / 4) - 1179  # Julian calendar
    elif req_date >= first_gregorian:
        b: float = floor(year / 400) - floor(year / 100) + floor(year / 4)  # Gregorian calendar
    else:
        raise IndexError("The requested date never happened")

    jd: float = 365.0 * year - 679004.0 + 2400000.5 + b + floor(30.6001 * (month + 1)) + day
    day_fraction: float = (int(hour) + int(minute) / 60.0 + sec / 3600.0) / 24.0
    return jd + day_fraction


def inv_julian_day(jd: float) -> Tuple[int, int, int, int, int, float]:
    """
    Convert a Julian date into a calendar date.

    :param jd:
        Julian date
    :return:
        Calendar date
    """
    day_fraction: float = (jd + 0.5) - floor(jd + 0.5)
    hour: int = int(floor(24 * day_fraction))
    minute: int = int(floor(fmod(1440 * day_fraction, 60)))
    sec: float = fmod(86400 * day_fraction, 60)

    # Number of whole Julian days. b = Number of centuries since the Council of Nicaea.
    # c = Julian Day number as if century leap years happened.
    # Use floor() rather than int() throughout, since int() rounds negative numbers towards zero, which gives wrong
    # dates before JD 0 (4713 BC)
    a: int = floor(jd + 0.5)
    if a < 2361222.0:  # Thu 1752 Sep 14 12:00:00
        c: int = a + 1524  # Julian calendar
    else:
        b: int = floor((a - 1867216.25) / 36524.25)
        c: int = a + b - (b // 4) + 1525  # Gregorian calendar
    d: int = floor((c - 122.1) / 365.25)  # Number of 365.25 periods, starting the year at the end of February
    e_: int = 365 * d + d // 4  # Number of days accounted for by these
    f: int = floor((c - e_) / 30.6001)  # Number of 30.6001 days periods (a.k.a. months) in remainder
    day: int = c - e_ - floor(30.6001 * f)
    month: int = int(floor(f - 1 - 12 * (f >= 14)))
    year: int = int(floor(d - 4715 - int(month >= 3)))
    return year, month, day, hour, minute, sec


def date_string(utc: float) -> str:
    """
    Create a human-readable date from a unix time.

    :param utc:
        Unix time
    :return:
        Human-readable string
    """
    jd: float = jd_from_unix(utc=utc)
    x: Tuple[int, int, int, int, int, float] = inv_julian_day(jd=jd)
    return "{:02d}/{:02d}/{:04d} {:02d}:{:02d}".format(x[2], x[1], x[0], x[3], x[4])


# Returns a Unix timestamp from a Julian Day number
def unix_from_jd(jd: float) -> float:
    """
    Convert a Julian date into a unix time.

    :param jd:
        Julian date
    :return:
        Float unix time
    """
    return 86400.0 * (jd - 2440587.5)


def jd_from_unix(utc: float) -> float:
    """
    Convert a unix time into a Julian date.

    :param utc:
        Unix time
    :return:
        Float Julian date
    """
    return (utc / 86400.0) + 2440587.5


# ----------------- Sidereal time -----------------

def sidereal_time(utc: float) -> float:
    """
    Turns a unix time into a sidereal time (in hours, at Greenwich)

    :param utc:
        Unix time
    :return:
        float, sidereal time in hours
    """
    u: float = utc
    j: float = 40587.5 + u / 86400.0  # Julian date - 2400000
    t: float = (j - 51545.0) / 36525.0  # Julian century (no centuries since 2000.0)
    st: float = ((
                         280.46061837 +
                         360.98564736629 * (j - 51545.0) +  # See pages 87-88 of Astronomical Algorithms, by Jean Meeus
                         0.000387933 * t * t -
                         t * t * t / 38710000.0
                 ) % 360) * 12 / 180
    return st  # sidereal time, in hours. RA at zenith in Greenwich.


# ----------------- Galactic coordinates -----------------

def galactic_project(ra: float, dec: float) -> Tuple[float, float]:
    """
    Convert a position in (RA, Dec) J2000 coordinates into galactic coordinates, following the recipe on
    pp. 30-31 of Binney & Merrifield

    :param ra:
        Right ascension, hours, J2000
    :param dec:
        Declination, deg, J2000
    :return:
        Galactic longitude, latitude, degrees
    """
    ra *= pi / 12
    dec *= pi / 180

    l_cp: float = 122.93192 * pi / 180  # Galactic longitude of the north celestial pole (J2000)
    ra_gp: float = 192.85948 * pi / 180
    dec_gp: float = 27.12825 * pi / 180

    b: float = asin(sin(dec) * sin(dec_gp) + cos(dec_gp) * cos(dec) * cos(ra - ra_gp))
    l_sin: float = cos(dec) * sin(ra - ra_gp) / cos(b)
    l_cos: float = (cos(dec_gp) * sin(dec) - sin(dec_gp) * cos(dec) * cos(ra - ra_gp)) / cos(b)
    l: float = l_cp - atan2(l_sin, l_cos)

    # Make sure that output angles are within range
    while b < -pi:
        b += 2 * pi
    while b > pi:
        b -= 2 * pi
    while l < 0:
        l += 2 * pi
    while l > 2 * pi:
        l -= 2 * pi

    # Output angles
    return l * 180 / pi, b * 180 / pi


def galactic_inv_project(l: float, b: float) -> Tuple[float, float]:
    """
    Convert a position in galactic coordinates into (RA, Dec) J2000 coordinates, following the recipe on
    pp. 30-31 of Binney & Merrifield

    :param l:
        Galactic longitude, degrees
    :param b:
        Galactic latitude, degrees
    :return:
        Right ascension, hours, J2000 ; Declination, deg, J2000
    """
    l *= pi / 180
    b *= pi / 180

    l_cp: float = 122.93192 * pi / 180  # Galactic longitude of the north celestial pole (J2000)
    ra_gp: float = 192.85948 * pi / 180
    dec_gp: float = 27.12825 * pi / 180

    dec: float = asin(sin(b) * sin(dec_gp) + cos(dec_gp) * cos(b) * cos(l_cp - l))
    a_sin: float = cos(b) * sin(l_cp - l) / cos(dec)
    a_cos: float = (cos(dec_gp) * sin(b) - sin(dec_gp) * cos(b) * cos(l_cp - l)) / cos(dec)
    ra: float = atan2(a_sin, a_cos) + ra_gp

    # Make sure that output angles are within range
    while dec < -pi:
        dec += 2 * pi
    while dec > pi:
        dec -= 2 * pi
    while ra < 0:
        ra += 2 * pi
    while ra > 2 * pi:
        ra -= 2 * pi

    # Output angles
    return ra * 12 / pi, dec * 180 / pi


# ----------------- Strings to describe bearings -----------------

def azimuth_to_direction(azimuth: float, full_name: bool = False) -> str:
    """
    Convert an azimuth, degrees, to a direction string.

    :param azimuth:
        Azimuth, clockwise from north, in degrees.
    :param full_name:
        If true, return e.g. 'north'. If false, return e.g. 'N'.
    :return:
        Direction name
    """

    rotation: float = 360.
    step: float = rotation / len(directions_abbrev)
    direction_index: int = floor(((azimuth + step / 2 + rotation * 10) % 360) / step)

    if full_name:
        return directions_full[direction_index]
    else:
        return directions_abbrev[direction_index]
