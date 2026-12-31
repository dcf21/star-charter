#!/usr/bin/python3
# -*- coding: utf-8 -*-
# report_binary_status.py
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
Report on the status of the binary_*.bin files in this directory, which are written by the C code to cache
ephemeris data. For each file, report when it was generated, by which software version, the number of objects it
contains, and the number and time span of the epochs it covers.

There are two file formats:

* binary_de*.bin, written by <jpl_dumpBinaryData> in src/ephemCalc/jpl.c, which contain a NASA JPL DE4xx
  ephemeris.
* All other binary_*.bin files (planets, asteroids, comets), written by <orbitalElements_writeHeaders> and
  <orbitalElements_startWritingBinaryData> in src/ephemCalc/orbitalElements.c, which contain tables of orbital
  elements.

The binary files are written with native byte order and no structure padding between header fields, so this script
must be run on a machine with the same architecture as the one which wrote them.
"""

import argparse
import glob
import math
import os
import struct
import sys
import time

import numpy as np

# Length of each object name in the orbital elements files; must match OBJECT_NAME_LENGTH in orbitalElements.h
OBJECT_NAME_LENGTH = 24

# Header of orbital elements files: see <orbitalElementSet> in orbitalElements.h. Each field is written by a separate
# call to fwrite(), so there is no padding between them.
ORBITAL_HEADER = struct.Struct("=i d 24s 64s i i i i")

# Layout of the <objectNames> structure in orbitalElements.h
OBJECT_NAMES_SIZE = struct.calcsize("ii{0}s{0}s".format(OBJECT_NAME_LENGTH))

# Layout of the <orbitalElements> structure in orbitalElements.h
ORBITAL_ELEMENTS_DTYPE = np.dtype([
    ('number', np.int32),
    ('secureOrbit', np.int32),
    ('epochOsculation', np.float64),
    ('epochPerihelion', np.float64),
    ('absoluteMag', np.float64),
    ('meanAnomaly', np.float64),
    ('argumentPerihelion', np.float64),
    ('argumentPerihelion_dot', np.float64),
    ('longAscNode', np.float64),
    ('longAscNode_dot', np.float64),
    ('inclination', np.float64),
    ('inclination_dot', np.float64),
    ('eccentricity', np.float64),
    ('eccentricity_dot', np.float64),
    ('semiMajorAxis', np.float64),
    ('semiMajorAxis_dot', np.float64),
    ('slopeParam_n', np.float64),
    ('slopeParam_G', np.float64),
])

# Header of JPL DE4xx files: start JD, end JD, step (days), AU (km), record length, record count, then the
# 15x3 shape array from GROUP 1050 of the DE4xx header. See <jpl_dumpBinaryData> in jpl.c.
JPL_HEADER = struct.Struct("=d d d d i i")
JPL_SHAPE_WIDTH = 15
JPL_SHAPE_HEIGHT = 3
JPL_SHAPE = struct.Struct("={:d}i".format(JPL_SHAPE_WIDTH * JPL_SHAPE_HEIGHT))

# Names of the 15 bodies in the JPL shape array, in order
JPL_BODY_NAMES = ["Mercury", "Venus", "Earth-Moon barycentre", "Mars", "Jupiter", "Saturn", "Uranus", "Neptune",
                  "Pluto", "Moon (geocentric)", "Sun", "Nutations", "Lunar librations", "Lunar Euler angle rates",
                  "TT-TDB"]

# Number of objects whose orbital elements to process at once, to limit memory usage
OBJECT_CHUNK_SIZE = 100000


def jd_to_calendar(jd: float) -> str:
    """
    Convert a Julian date into a calendar date string. Dates before 15 October 1582 are given in the Julian calendar;
    later dates in the Gregorian calendar. Years use astronomical numbering (1 BC = year 0).

    :param jd:
        Julian date
    :return:
        String representation of the calendar date
    """
    if not math.isfinite(jd):
        return "—"

    # Algorithm from Richards (2013), Explanatory Supplement to the Astronomical Almanac, section 15.11.3.
    # Python's floor division makes it valid for negative Julian dates.
    jd_noon = jd + 0.5
    day_number = math.floor(jd_noon)
    day_fraction = jd_noon - day_number

    f = day_number + 1401
    if day_number >= 2299161:
        f += (((4 * day_number + 274277) // 146097) * 3) // 4 - 38
    e = 4 * f + 3
    g = (e % 1461) // 4
    h = 5 * g + 2
    day = (h % 153) // 5 + 1
    month = ((h // 153 + 2) % 12) + 1
    year = e // 1461 - 4716 + (12 + 2 - month) // 12

    seconds = int(round(day_fraction * 86400))
    seconds = min(seconds, 86399)
    return "{:5d}-{:02d}-{:02d} {:02d}:{:02d}".format(year, month, day, seconds // 3600, (seconds // 60) % 60)


def format_jd(jd: float) -> str:
    """
    Format a Julian date, together with its calendar date.

    :param jd:
        Julian date
    :return:
        String representation
    """
    return "JD {:12.2f}  ({})".format(jd, jd_to_calendar(jd))


def format_unix_time(unix_time: float) -> str:
    """
    Format a Unix time as a UTC date string.

    :param unix_time:
        Unix time
    :return:
        String representation
    """
    return time.strftime("%Y-%m-%d %H:%M:%S UTC", time.gmtime(unix_time))


def decode_c_string(raw: bytes) -> str:
    """
    Decode a NULL-terminated C string from a fixed-length byte buffer.

    :param raw:
        The raw bytes
    :return:
        The decoded string
    """
    return raw.split(b"\0", 1)[0].decode("utf-8", errors="replace")


def print_field(name: str, value) -> None:
    """
    Print a single line of the report.

    :param name:
        Name of the field
    :param value:
        Value of the field
    """
    print("    {:<22s}: {}".format(name, value))


def report_jpl_file(filename: str) -> None:
    """
    Report on the status of a binary file containing a NASA JPL DE4xx ephemeris.

    :param filename:
        The filename of the binary file
    """
    file_size = os.path.getsize(filename)
    with open(filename, "rb") as f:
        header_bytes = f.read(JPL_HEADER.size + JPL_SHAPE.size)
    if len(header_bytes) < JPL_HEADER.size + JPL_SHAPE.size:
        print_field("Error", "File too short to contain headers")
        return

    jd_start, jd_end, step, au, record_length, record_count = JPL_HEADER.unpack_from(header_bytes, 0)
    shape = JPL_SHAPE.unpack_from(header_bytes, JPL_HEADER.size)

    # Bodies with a non-zero number of Chebyshev coefficients are present in the ephemeris
    bodies = [JPL_BODY_NAMES[i] for i in range(JPL_SHAPE_WIDTH) if shape[i * JPL_SHAPE_HEIGHT + 1] > 0]

    expected_size = JPL_HEADER.size + JPL_SHAPE.size + 8 * record_length * record_count

    print_field("Format", "NASA JPL DE4xx ephemeris")
    print_field("Generated", "not recorded (file last modified {})".format(format_unix_time(os.path.getmtime(filename))))
    print_field("Software version", "not recorded")
    print_field("Objects", "{:d} ({})".format(len(bodies), ", ".join(bodies)))
    print_field("Epochs", "{:d} records of {:g} days".format(record_count, step))
    print_field("Time span start", format_jd(jd_start))
    print_field("Time span end", format_jd(jd_end))
    print_field("Astronomical unit", "{:.3f} km".format(au))
    print_field("File size", "{:,d} bytes{}".format(
        file_size, "" if file_size == expected_size else " (EXPECTED {:,d} bytes)".format(expected_size)))


def report_orbital_elements_file(filename: str) -> None:
    """
    Report on the status of a binary file containing tables of orbital elements.

    :param filename:
        The filename of the binary file
    """
    file_size = os.path.getsize(filename)
    with open(filename, "rb") as f:
        header_bytes = f.read(ORBITAL_HEADER.size)
    if len(header_bytes) < ORBITAL_HEADER.size:
        print_field("Error", "File too short to contain headers")
        return

    (ready, creation_epoch, software_version, hostname,
     max_objects, object_count, object_secure_count, epoch_max_count) = ORBITAL_HEADER.unpack(header_bytes)

    print_field("Format", "Orbital elements")
    print_field("Generated", "{} on host <{}>".format(format_unix_time(creation_epoch), decode_c_string(hostname)))
    print_field("Software version", decode_c_string(software_version))
    print_field("Ready flag", "{:d}{}".format(ready, "" if ready == 1 else " (FILE INCOMPLETE)"))
    print_field("Objects", "{:,d} (of which {:,d} secure; capacity {:,d})".format(
        object_count, object_secure_count, max_objects))

    # Positions of the tables within the file
    offset_names = ORBITAL_HEADER.size
    offset_secure = offset_names + max_objects * OBJECT_NAMES_SIZE
    offset_epoch_counts = offset_secure + max_objects * 4
    offset_elements = offset_epoch_counts + max_objects * 4
    expected_size = offset_elements + max_objects * epoch_max_count * ORBITAL_ELEMENTS_DTYPE.itemsize

    if file_size != expected_size:
        print_field("File size", "{:,d} bytes (EXPECTED {:,d} bytes)".format(file_size, expected_size))
        return

    # Read the number of epochs available for each object
    object_count = max(0, min(object_count, max_objects))
    epoch_counts = np.fromfile(filename, dtype=np.int32, count=object_count, offset=offset_epoch_counts)
    epoch_counts = np.clip(epoch_counts, 0, epoch_max_count)

    # Scan the orbital elements table for the range of epochs of osculation. Some catalogues (e.g. comets) leave the
    # epoch of osculation unset, which is stored as zero; exclude these from the time span, but count them.
    elements = np.memmap(filename, dtype=ORBITAL_ELEMENTS_DTYPE, mode="r", offset=offset_elements,
                         shape=(max_objects, epoch_max_count))
    epoch_min = math.inf
    epoch_max = -math.inf
    unset_epoch_count = 0
    epoch_slots = np.arange(epoch_max_count)
    for chunk_start in range(0, object_count, OBJECT_CHUNK_SIZE):
        chunk_end = min(chunk_start + OBJECT_CHUNK_SIZE, object_count)
        epochs = np.array(elements['epochOsculation'][chunk_start:chunk_end])
        stored = epoch_slots[np.newaxis, :] < epoch_counts[chunk_start:chunk_end, np.newaxis]
        unset = stored & ((epochs == 0) | ~np.isfinite(epochs))
        valid = stored & ~unset
        unset_epoch_count += int(np.sum(unset))
        if np.any(valid):
            epoch_min = min(epoch_min, float(np.min(epochs[valid])))
            epoch_max = max(epoch_max, float(np.max(epochs[valid])))
    del elements

    print_field("Epochs", "{:,d} element sets stored (up to {:d} per object; {:,d} objects have none)".format(
        int(np.sum(epoch_counts)), epoch_max_count, int(np.sum(epoch_counts == 0))))
    if unset_epoch_count > 0:
        print_field("Unset epochs", "{:,d} element sets have no epoch of osculation".format(unset_epoch_count))
    if math.isfinite(epoch_min):
        print_field("Time span start", format_jd(epoch_min))
        print_field("Time span end", format_jd(epoch_max))
    else:
        print_field("Time span", "no epochs stored")
    print_field("File size", "{:,d} bytes".format(file_size))


def report_binary_status(filenames: list) -> None:
    """
    Report on the status of a list of binary files.

    :param filenames:
        The list of filenames to report on
    """
    for filename in filenames:
        print("{}:".format(os.path.basename(filename)))
        if os.path.basename(filename).startswith("binary_de"):
            report_jpl_file(filename=filename)
        else:
            report_orbital_elements_file(filename=filename)
        print()


if __name__ == "__main__":
    # Read command-line arguments
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('files', nargs='*',
                        help="The binary files to report on. Default: all binary_*.bin files in this script's "
                             "directory.")
    args = parser.parse_args()

    files = args.files
    if not files:
        files = sorted(glob.glob(os.path.join(os.path.dirname(os.path.abspath(__file__)), "binary_*.bin")))
    if not files:
        print("No binary files found.")
        sys.exit(1)

    report_binary_status(filenames=files)
