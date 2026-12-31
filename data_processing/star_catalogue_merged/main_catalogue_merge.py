#!/usr/bin/python3
# -*- coding: utf-8 -*-
# main_catalogue_merge.py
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
Take the Bright Star, Hipparcos, Tycho Catalogues, Gaia EDR3, and merge them with all the catalogue IDs
listed for each star.
"""

import argparse
import glob
import gzip
import logging
import numpy as np
import os
import re
import shutil
import sys

from math import asin, atan2, cos, floor, hypot, isfinite, pi, sin
from typing import Any, Callable, Dict, Final, Optional, List, Set, Tuple

from star_database.star_descriptor import StarDescriptor, StarList, debugging_active, emit_debugging
from star_database.star_descriptor import angular_separation_arcsec, output_epoch, position_at_epoch, \
    position_epoch_by_source, propagate_position, proper_motion_components
from star_database.star_name_conversion import StarNameConversion

# File path of this script, used to locate input and output paths
our_path: Final[str] = os.path.split(os.path.abspath(__file__))[0]
input_path: Final[str] = os.path.join(our_path, "../../data/stars")
output_path: Final[str] = os.path.join(our_path, "../../data_generated/star_catalogue_merged")

# Reject parallaxes with more than a 30% error
maximum_allowed_parallax_error: Final[float] = 0.3

# Bright Star Catalogue entries whose variable-star designation belongs to another component of the system, which the
# catalogue doesn't list separately. HR number -> (designation, Tycho ID of the star which it belongs to).
ybsc_misattributed_variables: Final[Dict[int, Tuple[str, str]]] = {
    2891: ("YY Gem", "2453-1918-1"),  # Castor A; YY Gem is Castor C, 71 arcsec away
}


def assign_misattributed_variables(star_data: StarList) -> None:
    """
    Give each variable-star designation which the Bright Star Catalogue lists against the wrong component of a
    system (see <ybsc_misattributed_variables>) to the star it belongs to.

    :param star_data:
        The list of stars we are populating.
    :return:
        None
    """
    hr_num: int
    designation: str
    tycho_id: str
    for hr_num, (designation, tycho_id) in ybsc_misattributed_variables.items():
        matches: List[StarDescriptor] = star_data.lookup_by_tycho_id(tycho_id=tycho_id)
        if len(matches) != 1:
            logging.info("Could not find TYC {} to give it the designation <{}>".format(tycho_id, designation))
            continue
        star: StarDescriptor = matches[0]
        if designation not in (star.names_catalogue_ref or []):
            star.add_catalogue_name(new_name=designation)
        star.is_variable = True
        star_data.add_star(star_descriptor=star)

def remove_unconfirmed_tycho_1_stars(target: StarList) -> None:
    """
    Delete the stars which only Tycho-1 lists, without a colour, and which Gaia EDR3 doesn't confirm.

    We read Tycho-1 entries which have no B-V colour so as to pick up real stars which no other catalogue we read lists
    (e.g. Castor C, YY Gem). But most such entries are spurious detections, which Tycho-2 dropped: of about 900 that
    no other catalogue matched, about 750 have no Gaia counterpart, although Gaia is complete at their magnitudes. Many
    have implausible proper motions, and some are within a few arcseconds of a real star of the same brightness,
    which they would duplicate on charts.

    :param target:
        The list of stars we are populating.
    :return:
        None
    """
    target.star_db.c.execute("""
SELECT s.id FROM stars s
WHERE s.source_pos='tycho1' AND s.color_bv IS NULL AND s.names_edr3_id IS NULL AND s.is_immutable=0
  AND s.names_hip_num IS NULL AND s.names_hd_num IS NULL AND s.names_bs_num IS NULL AND s.names_ccdm IS NULL
  AND s.child_of IS NULL AND NOT EXISTS (SELECT 1 FROM stars x WHERE x.child_of=s.id);
""")
    star_ids: List[int] = [row['id'] for row in target.star_db.c.fetchall()]
    star_id: int
    for star_id in star_ids:
        star: StarDescriptor
        for star in list(target.star_db.search(star_id=star_id)):
            target.star_db.delete_star(s=star)
    logging.info("-> Removed {:,} stars listed only by Tycho-1, with no colour or Gaia counterpart.".format(
        len(star_ids)))


def generate_debugging_output(target: StarList, new_entries: StarList) -> None:
    """
    Generate verbose debugging information about the list of catalogue references in <debug_targets>.

    :param target:
        The target star database we are to populate.
    :param new_entries:
        The database of new stars to add into the target database.
    :return:
        None
    """

    # Loop over all the objects we are to add
    new_star: StarDescriptor
    for new_star in new_entries.star_db.search(order_by='id', sort_direction='asc'):
        # Search for matches
        matches: List[Tuple[StarDescriptor, Dict[str, int]]]
        matches = target.match_star(new_star=new_star, new_catalogue=new_entries)

        # Decide whether verbose logging is needed for this target
        display_debugging: bool = emit_debugging(star_list=[new_star] + [i[0] for i in matches])

        # Display verbose logging where needed
        if display_debugging:
            logging.info("Verbose tracking -- New star {} matches {}".format(new_star, matches))


def list_multiple_star_systems(target: StarList, mag_cutoff: Optional[float] = None, child_of: Optional[int] = None,
                               min_children: Optional[int] = None, max_children: Optional[int] = None,
                               indent_level: int = 1, output_logs: bool = True) -> List[str]:
    """
    Display a list of the brightest multiple-star systems.

    :param target:
        The target star database.
    :param mag_cutoff:
        Do not show stars fainter than this.
    :param child_of:
        Show the descendents of a specific parent system.
    :param min_children:
        Only show systems with at least this number of children.
    :param max_children:
        Only show systems with up to this number of children.
    :param indent_level:
        The level of indent to use
    :param output_logs:
        If true, emit logging output.
    :return:
        List of strings
    """

    output: List[str] = []

    # Set up filters
    filters: dict = {
        'order_by': 'mag'
    }

    if child_of is None:
        filters['has_parent'] = False
        filters['is_parent'] = True
    else:
        filters['child_of'] = child_of

    # Loop over all the parent stars in the database
    star: StarDescriptor
    for star in target.star_db.search(**filters):
        if (mag_cutoff is not None) and ((star.mag_reference is None) or (star.mag_reference > mag_cutoff)):
            break
        indent: str = "--> " * indent_level
        output_str: str = "{} {} (mag {:.1f})".format(indent, str(star), star.reference_magnitude())
        child_logging: List[str] = list_multiple_star_systems(
            target=target, mag_cutoff=mag_cutoff, indent_level=indent_level + 1, output_logs=False, child_of=star.id)

        if (
                ((min_children is None) or (len(child_logging) >= min_children)) and
                ((max_children is None) or (len(child_logging) <= max_children))
        ):
            output.append(output_str)
            output.extend(child_logging)

    # If requested display output
    if output_logs:
        for item in output:
            logging.info(item)

    # Return output
    return output


def display_multiple_star_statistics(target: StarList) -> None:
    """
    Display statistics about the membership of multiple-star systems.

    :param target:
        The target star database.
    :return:
        None
    """

    # Multiple star parents
    parents: Dict[int, Dict[str, Optional[int]]] = {}

    parent_stub: Dict[str, Optional[int]] = {
        'child_count': 0,
        'max_child_depth': 0,
        'parent_id': None
    }

    # Loop over all the stars in the database
    new_star: StarDescriptor
    for new_star in target.star_db.search(order_by='id', has_parent=True):
        parent_id: int = new_star.child_of
        if parent_id not in parents:
            parents[parent_id] = parent_stub.copy()
        parents[parent_id]['child_count'] += 1
    for new_star in target.star_db.search(order_by='id', has_parent=True):
        if new_star.id in parents:
            parents[new_star.id]['parent_id'] = new_star.child_of

    # Display histogram of the number of members in each system.
    histogram: Dict[int, int] = {}
    for parent in parents.values():
        child_count: int = parent['child_count']
        if child_count not in histogram:
            histogram[child_count] = 0
        histogram[child_count] += 1

    # Produce no output if there are no multiple-star systems to report
    if len(histogram) == 0:
        return

    logging.info("Multiple star systems membership histogram")
    for child_count in sorted(histogram.keys()):
        logging.info("--> Systems with {:3d} members: {:4d}".format(child_count, histogram[child_count]))

    # Display histogram of the hierarchy depth of each system.
    for parent in parents.values():
        family_tree: List[dict] = [parent]
        while family_tree[-1]['parent_id'] is not None:
            family_tree.append(parents[family_tree[-1]['parent_id']])
        family_tree[-1]['max_child_depth'] = len(family_tree)

    histogram: Dict[int, int] = {}
    for parent in parents.values():
        max_child_depth: int = parent['max_child_depth']
        if max_child_depth > 0:
            if max_child_depth not in histogram:
                histogram[max_child_depth] = 0
            histogram[max_child_depth] += 1

    logging.info("Multiple star systems depth histogram")
    for child_count in sorted(histogram.keys()):
        logging.info("--> Systems with {:3d} levels of children: {:4d}".format(
            child_count, histogram[child_count]))


def merge_databases(target: StarList, new_entries: StarList, source: str, create_new_entries: bool) -> None:
    """
    Merge all the stars into the <target> catalogue, matching by ID where possible.

    :param target:
        The target star database we are to populate.
    :param new_entries:
        The database of new stars to add into the target database.
    :param source:
        The name of the catalogue of new entries (used in log messages).
    :param create_new_entries:
        Boolean flag indicating whether we're allowed to insert entirely new records into the star catalogue.
    :return:
        None
    """

    # Distance beyond which we report a warning that a star match seems dubious
    match_threshold: Final[float] = 0.025

    # Count outcomes
    matches_ambiguous: int = 0
    matches_multiple_star: int = 0
    matches_single_star: int = 0
    matches_by_position: int = 0
    matches_new_star: int = 0
    total_stars: int = 0

    # Loop over all the objects we are to add
    new_star: StarDescriptor
    for new_star in new_entries.star_db.search(order_by='id', sort_direction='asc'):
        total_stars += 1

        # Search for matches
        matches: List[Tuple[StarDescriptor, Dict[str, int]]]
        matches = target.match_star(new_star=new_star, new_catalogue=new_entries)
        matches_immutable: bool = any([i[0].immutable for i in matches])

        # If we had multiple ambiguous matches, issue a warning
        if len(matches) > 1:
            matches_ambiguous += 1
            if matches_immutable:
                # If any of the matched stars are immutable, ignore this match
                continue
            filter_multiple_matches(target=target, new_star=new_star, matches=matches,
                                    create_new_entries=create_new_entries)

        # If we got a match, merge the new entry into the match
        elif len(matches) > 0:
            old_star: StarDescriptor = matches[0][0]
            match_count_by_catalogue: Dict[str, int] = matches[0][1]

            # The number of stars in the new data source that match <old_star>. If this is greater than one, then
            # this has been resolved into a multiple-star system.
            new_entry_count_for_old_star: int = max(match_count_by_catalogue.values())

            if new_entry_count_for_old_star <= 1:
                # Star has not been split into a multiple-star system
                matches_single_star += 1

                # If we are matching a pre-existing star, check we are not moving it too far
                if ((old_star.ra is not None) and isfinite(old_star.ra) and
                        (old_star.decl is not None) and isfinite(old_star.decl) and
                        (new_star.ra is not None) and isfinite(new_star.ra) and
                        (new_star.decl is not None) and isfinite(new_star.decl)):
                    old_star.check_positions_agree(
                        other=new_star, cat_name_new=source, threshold=match_threshold)

                # Merge new data into old entry
                old_star.merge_new_data(new_star=new_star)
                target.add_star(star_descriptor=old_star)
            else:
                # Star has been split into a multiple star system
                matches_multiple_star += 1

                if matches_immutable:
                    continue

                # Mark this as a subcomponent of the multiple star system
                split_multiple_star(target=target, match_count_by_catalogue=match_count_by_catalogue,
                                    new_star=new_star, old_star=old_star)
        else:
            # Star did not match any existing database entries
            positional_match: Optional[StarDescriptor] = match_by_position(target=target, new_star=new_star)
            if positional_match is not None:
                # Check whether the star is a good positional match to any previous database entry
                matches_by_position += 1

                if positional_match.immutable:
                    continue

                positional_match.merge_new_data(new_star=new_star)
                target.add_star(star_descriptor=positional_match)
            else:
                matches_new_star += 1
                if create_new_entries:
                    target.add_star(star_descriptor=new_star)

    # Final logging update
    logging.info("""
-> Found {:,} new stars; {:,} existing singletons; {:,} new multiple stars; {:,} ambiguous catalogue IDs; \
{:,} matches by position; total {:,}.
""".format(matches_new_star, matches_single_star, matches_multiple_star, matches_ambiguous, matches_by_position,
           total_stars).strip())
    logging.info("-> Total of {:,} stars in database.".format(len(target)))


def match_by_position(target: StarList, new_star: StarDescriptor) -> Optional[StarDescriptor]:
    """
    Try to match a new star against existing stars, purely by its position and magnitude.

    :param target:
        The list of stars that we are populating.
    :param new_star:
        The new star to add to the list.
    :return:
        The star descriptor for any matching star.
    """

    # Discard stars with missing data
    if (new_star.ra is None) or (new_star.decl is None) or (new_star.mag_reference is None):
        return None

    # For brighter stars, use a bigger matching radius; linear interpolation between; constant values outside
    # transitional range
    t: Final[dict] = {
        'mag_min': 6,
        'mag_max': 3,
        'radius_min': 0.6 / 60 / 60,  # 0.6 arcseconds
        'radius_max': 3. / 60 / 60,  # 3 arcseconds
    }

    scaling: Final[float] = max(0., min(1., (new_star.mag_reference - t['mag_max']) / (t['mag_min'] - t['mag_max'])))
    position_tolerance: Final[float] = t['radius_min'] * scaling + t['radius_max'] * (1 - scaling)
    mag_tolerance: Final[float] = 0.1  # 0.1 magnitudes

    matches: List[StarDescriptor] = list(target.star_db.search_by_position(
        ra=new_star.ra, decl=new_star.decl, mag=new_star.mag_reference,
        position_tolerance=position_tolerance, mag_tolerance=mag_tolerance
    ))

    if len(matches) == 1:
        positional_match: StarDescriptor = matches[0]
        if emit_debugging(star_list=[new_star, positional_match]):
            logging.info("Matched <{}> to <{}>; separation <{:.4f} arcsec>".format(
                new_star, positional_match, new_star.angular_separation(other=positional_match) * 3600))
        return positional_match
    else:
        return None


def filter_multiple_matches(target: StarList, new_star: StarDescriptor,
                            matches: List[Tuple[StarDescriptor, Dict[str, int]]], create_new_entries: bool) -> None:
    """
    Handle cases where a data record <new_star> matches more than one entry in the database of stars. Choose which
    entry to merge the new data into.

    :param target:
        The list of stars that we are populating.
    :param new_star:
        The new star to add to the list, which matches multiple possible entries in <target>.
    :param matches:
        The list of entries in <target> that <new_star> matches.
    :param create_new_entries:
        Boolean flag indicating whether we're allowed to insert an entirely new record into the star catalogue, if
        none of the matches can take the new data.
    """

    output_debugging: Final[bool] = emit_debugging(star_list=[new_star])

    if output_debugging:
        logging.warning("Ambiguous match of <{new_name}> to <{old_names}>".format(
            new_name=str(new_star), old_names=">    <".join([str(item) for item in matches])
        ))

    # Compile information about each match
    match_info: List[Tuple[StarDescriptor, dict, dict]] = []
    for match in matches:
        # Count conflicting IDs
        conflicting_ids: int = 0
        for catalogue in ('edr3', 'tyc', 'hip', 'hd', 'nsv', 'bs'):
            old_star_ref = match[0].get_catalogue_name(catalogue=catalogue)
            new_star_ref = new_star.get_catalogue_name(catalogue=catalogue)
            if (old_star_ref is not None) and (new_star_ref is not None) and (old_star_ref != new_star_ref):
                conflicting_ids += 1

        # Compile match statistics
        i: dict = {
            'is_parent': match[0].is_parent,
            'is_child': match[0].child_of is not None,
            'parent_of_other_match': len([1 for x in matches if x[0].child_of == match[0].id]),
            'match_siblings': max(match[1].values()),
            'conflicting_ids': conflicting_ids,
            'processed': False
        }

        i['reject'] = i['parent_of_other_match']
        i['must_preserve'] = i['is_parent'] or i['is_child']
        i['must_split'] = (i['match_siblings'] > 1)
        i['simple_merge'] = (not i['must_preserve']) and (not i['must_split'])

        # Add to list
        match_info.append((match[0], match[1], i))

    # Categorise matches
    merge_matches: List[Tuple[StarDescriptor, dict, dict]] = []
    rejected_matches: List[Tuple[StarDescriptor, dict, dict]] = []
    final_match: Optional[Tuple[StarDescriptor, dict, dict]] = None

    for i in match_info:  # Item we can merge simply
        if (not i[2]['reject']) and i[2]['simple_merge']:
            i[2]['processed'] = True
            merge_matches.append(i)
    for i in match_info:  # Item where we are a child of a binary system
        if (not i[2]['reject']) and (not i[2]['processed']) and (final_match is None) and i[2]['must_split']:
            i[2]['processed'] = True
            final_match = i
    for i in match_info:  # Item we must preserve because it is a parent / child
        if (not i[2]['reject']) and (not i[2]['processed']) and (final_match is None) and i[2]['must_preserve']:
            i[2]['processed'] = True
            final_match = i
    for i in match_info:  # Item we can't process
        if not i[2]['processed']:
            i[2]['processed'] = True
            rejected_matches.append(i)

    # If no existing star can take the new data, then only create a new record if we're allowed to. (A record from a
    # list of star names, which carries no position, must never become a star in its own right.)
    if (len(merge_matches) == 0) and (final_match is None) and not create_new_entries:
        if output_debugging:
            logging.warning("--> Discarding <{new_star}>, which matches only stars we can't merge it into".format(
                new_star=new_star))
        return

    # Remove the catalogue IDs by which the new data matched stars we are not merging it into, to avoid conflict. We
    # remove them from the new data only, so that any star we do merge it into keeps its own IDs.
    new_data: StarDescriptor = new_star.copy()
    for match in rejected_matches:
        for catalogue in ('edr3', 'tyc', 'hip', 'hd', 'nsv', 'bs'):
            if catalogue in match[1]:
                new_data.set_catalogue_name(catalogue=catalogue, name=None)

    # Do simple merge operations
    if len(merge_matches) > 0:
        # Merge stars
        merged_star: StarDescriptor = StarDescriptor()
        for item in merge_matches:
            merged_star.merge_new_data(new_star=item[0])
        merged_star.merge_new_data(new_star=new_data)

        if final_match is None:
            # Adopt ID of last merged stars
            merged_star.adopt_id_from(old_star=merge_matches[-1][0])
            # Delete all matches except the one whose ID we adopted
            for item in merge_matches[:-1]:
                target.star_db.delete_star(s=item[0])
        else:
            # Delete all matches
            for item in merge_matches:
                target.star_db.delete_star(s=item[0])
    else:
        merged_star = new_data

    # Split binary
    if (final_match is not None) and (final_match[2]['must_split']):
        split_multiple_star(target=target, match_count_by_catalogue=final_match[1],
                            new_star=merged_star, old_star=final_match[0])

    elif final_match is not None:
        # Preserve a parent or child star: merge the new data into its existing record, rather than replacing that
        # record with the new data (which may be no more than a name, with no position or brightness)
        preserved_star: StarDescriptor = final_match[0]
        preserved_star.merge_new_data(new_star=merged_star)
        target.add_star(star_descriptor=preserved_star)
        merged_star = preserved_star

    else:
        # Nothing more to preserve
        target.add_star(star_descriptor=merged_star)

    if output_debugging:
        logging.warning("--> Resolved <{new_star}> to become <{merged_star}>".format(
            new_star=new_star, merged_star=merged_star
        ))


def split_multiple_star(target: StarList, match_count_by_catalogue: Dict[str, int], new_star: StarDescriptor,
                        old_star: StarDescriptor) -> None:
    """
    Split a star record in the database to reflect that it has been resolved into a multiple-star system.

    :param target:
        The list of stars that we are populating.
    :param match_count_by_catalogue:
        The number of existing stars matching <new_star> in each star catalogue.
    :param new_star:
        The new star to add to the list, which has been identified as a member of a multiple-star system.
    :param old_star:
        The existing star in the list which is the parent record for the multiple-star system.
    """
    # Mark this as a subcomponent of the multiple star system
    new_star.child_of = old_star.id

    # The member star should not receive the catalogue ID of the whole system. For each catalogue ID, give
    # it to the child if it is unique, and to the parent if multiple stars match it.
    for catalogue in ('edr3', 'tyc', 'hip', 'hd', 'nsv', 'bs'):
        old_star_ref = old_star.get_catalogue_name(catalogue=catalogue)
        new_star_ref = new_star.get_catalogue_name(catalogue=catalogue)

        # If the entry is the same for both parent and child, then give it to the parent if it matches multiple
        # stars in the new data source, or the child if it matches only one star.
        if (old_star_ref is not None) and (old_star_ref == new_star_ref):
            if catalogue in match_count_by_catalogue and match_count_by_catalogue[catalogue] > 1:
                # Give to parent; delete from child
                new_star.set_catalogue_name(catalogue=catalogue, name=None)
            else:
                # Give to child; delete from parent
                old_star.set_catalogue_name(catalogue=catalogue, name=None)

        # If the entry differs for parent and child, then each keeps its own. The parent's entry may refer to a
        # component which the new catalogue doesn't list, but we know nothing about that component except what the
        # parent record says, so we don't create a record for it: a copy of the parent would be a second star with the
        # system's position and combined brightness.

    # Add new member star, and update the parent star
    target.add_star(star_descriptor=old_star)
    target.add_star(star_descriptor=new_star)
    if emit_debugging(star_list=[old_star, new_star]):
        logging.info("Splitting multiple star system -- parent {} and child {}.".format(old_star, new_star))


def conflicting_catalogue_ids(a: StarDescriptor, b: StarDescriptor) -> bool:
    """
    Check whether two stars have different IDs in the same catalogue, which means they are different stars.

    :param a:
        The first star.
    :param b:
        The second star.
    :return:
        True if the stars have conflicting catalogue IDs.
    """
    for catalogue in ('edr3', 'tyc', 'hip', 'hd', 'nsv', 'bs', 'ccdm'):
        a_ref = a.get_catalogue_name(catalogue=catalogue)
        b_ref = b.get_catalogue_name(catalogue=catalogue)
        if (a_ref is not None) and (b_ref is not None) and (a_ref != b_ref):
            return True
    return False


def absorb_record(target: StarList, keeper: StarDescriptor, other: StarDescriptor) -> None:
    """
    Merge a record which duplicates another into it. The merged record keeps the database ID, place in the hierarchy
    and data of <keeper>, and takes any catalogue IDs, names and designations it lacks from <other>, which is deleted.

    :param target:
        The list of stars.
    :param keeper:
        The record to keep.
    :param other:
        The duplicate record, to delete.
    :return:
        None
    """
    merged: StarDescriptor = other.copy()
    merged.merge_new_data(new_star=keeper)
    merged.adopt_id_from(old_star=keeper)
    for member in list(target.star_db.search(child_of=other.id)):
        member.child_of = keeper.id
        target.star_db.update_star(s=member)
    target.star_db.delete_star(s=other)
    target.add_star(star_descriptor=merged)
    keeper.merge_new_data(new_star=merged)


def read_hipparcos_doubles() -> List[Dict[str, Any]]:
    """
    Read the double stars which Hipparcos resolved into two components ("component solutions", flag C in field H59
    of the main catalogue). For these, the position in the catalogue is that of component A, and the catalogue gives
    the separation (rho) and position angle (theta) of component B from A, and their difference in magnitude. This
    was checked against Gaia EDR3 for 119 systems which Gaia resolves: the Hipparcos position matches Gaia's
    component A, and the position angle matches to within 10 degrees in 113 of them.

    :return:
        List of dictionaries describing each double star.
    """
    output: List[Dict[str, Any]] = []
    hipparcos_path: Final[str] = os.path.join(input_path, "tycho1/hip_main.dat.gz")
    for line in gzip.open(hipparcos_path, "rt"):
        f: List[str] = [item.strip() for item in line.split("|")]
        if (len(f) < 67) or (f[59] != "C") or (f[58] != "2"):
            continue
        try:
            item: Dict[str, Any] = {
                'hip': int(f[1]), 'mag': float(f[5]), 'ra': float(f[8]), 'decl': float(f[9]),
                'pm_ra': float(f[12]) if f[12] else 0., 'pm_dec': float(f[13]) if f[13] else 0.,
                'ccdm': f[55], 'n_sys': int(f[57]) if f[57] else 1, 'components': f[62] or "AB",
                'theta': float(f[63]), 'rho': float(f[64]), 'dmag': float(f[66])
            }
        except ValueError:
            continue
        if not item['ccdm']:
            continue
        output.append(item)
    return output


def arrange_hipparcos_doubles(target: StarList) -> None:
    """
    Arrange the double stars which Hipparcos resolved into a system record with two component records. Matching by
    catalogue IDs only finds the components of a system where two catalogues share an ID, so many doubles are left as
    a single record, or as two unrelated records (e.g. Castor B and Porrima B, which only the Bright Star Catalogue
    lists separately, at a position rounded to a few arcseconds). For each double:

    * the system record carries the Hipparcos number and the CCDM designation, and the combined brightness;
    * component A is the record at the Hipparcos position, and component B the record at the separation and
      position angle that Hipparcos gives, with roughly the expected brightness. A component which only has the
      Bright Star Catalogue's rounded position is moved to the position computed from the Hipparcos data;
    * a component which no catalogue lists separately (e.g. most pairs closer than 1 arcsecond) is created from the
      Hipparcos data, with the CCDM designation of the component (e.g. "05407-0157B") as its only catalogue ID.

    Stars from the manual list of catalogue entries (e.g. alpha Cru) are arranged like any other. That list fixes their
    catalogue IDs while the catalogues are merged, but alpha^1 Cru carries the Hipparcos number of the unresolved pair,
    so it still needs a system record. Manual entries are never absorbed into another record.

    :param target:
        The list of stars we are populating.
    :return:
        None
    """
    doubles: List[Dict[str, Any]] = read_hipparcos_doubles()
    logging.info("-> Read {:,} double stars resolved by Hipparcos".format(len(doubles)))
    hipparcos_epoch: Final[float] = position_epoch_by_source['hipparcos']
    outcomes: Dict[str, int] = {}

    def outcome(name: str) -> None:
        outcomes[name] = outcomes.get(name, 0) + 1

    def fetch(star_id: Optional[int]) -> Optional[StarDescriptor]:
        if star_id is None:
            return None
        stars: List[StarDescriptor] = list(target.star_db.search(star_id=star_id))
        return stars[0] if stars else None

    def ancestor_ids(star: StarDescriptor) -> List[int]:
        output: List[int] = []
        parent_id: Optional[int] = star.child_of
        while (parent_id is not None) and (parent_id not in output):
            output.append(parent_id)
            parent = fetch(parent_id)
            parent_id = parent.child_of if parent is not None else None
        return output

    def new_component(double: Dict[str, Any], ra: float, decl: float, mag: float, letter: str,
                      system: StarDescriptor) -> StarDescriptor:
        """
        Create a record for a component which no catalogue lists separately, from the Hipparcos data.
        """
        star: StarDescriptor = StarDescriptor()
        star.names_ccdm = double['ccdm'] + letter
        star.ra = ra
        star.decl = decl
        star.source_pos = 'hipparcos'
        star.proper_motion = hypot(double['pm_ra'], double['pm_dec'])
        star.proper_motion_pa = (atan2(double['pm_ra'], double['pm_dec']) * 180 / pi + 720) % 360
        star.parallax = system.parallax
        star.source_par = system.source_par
        star.mag_V = mag
        star.mag_V_source = 'hipparcos'
        star.child_of = system.id
        target.add_star(star_descriptor=star)
        return star

    for double in sorted(doubles, key=lambda d: d['mag']):
        matches: List[StarDescriptor] = target.lookup_by_hip_num(hip_num=double['hip'])
        if len(matches) == 0:
            outcome("no record with this Hipparcos number")
            continue
        hip_star: StarDescriptor = matches[0]

        # Predicted positions of the components at the Hipparcos epoch, and their magnitudes
        rho: float = double['rho']
        theta: float = double['theta'] * pi / 180
        a_ra, a_decl = double['ra'], double['decl']
        b_ra, b_decl = propagate_position(ra=a_ra, decl=a_decl, pm_ra=rho * 1000 * sin(theta),
                                          pm_dec=rho * 1000 * cos(theta), years=1)
        mag_a: float = double['mag'] + 2.5 * np.log10(1 + 10 ** (-0.4 * double['dmag']))
        mag_b: float = mag_a + double['dmag']

        # Component A's position at epoch J2000.0, around which we search for candidate records
        a_ra_2000, a_decl_2000 = propagate_position(ra=a_ra, decl=a_decl, pm_ra=double['pm_ra'],
                                                    pm_dec=double['pm_dec'], years=output_epoch - hipparcos_epoch)

        # The record for the whole system, if there already is one
        system: Optional[StarDescriptor] = None
        if hip_star.is_parent:
            system = hip_star
        elif hip_star.child_of is not None:
            system = fetch(hip_star.child_of)

        # Find candidate records for the two components. Records may be at other epochs, so search widely enough to
        # allow for proper motion between the epochs of the catalogues
        pm_total: float = hypot(double['pm_ra'], double['pm_dec']) / 1000  # arcsec / year
        search_radius: float = rho + 5 + pm_total * 30  # arcsec
        candidates: List[StarDescriptor] = []
        for star in target.star_db.search_by_position(ra=a_ra_2000, decl=a_decl_2000, mag=mag_b,
                                                      position_tolerance=search_radius / 3600, mag_tolerance=8):
            if system is not None and star.id == system.id:
                continue
            if star.is_parent and star.id != hip_star.id:
                continue  # Another system
            if (star.child_of is not None) and ((system is None) or (star.child_of != system.id)):
                continue  # A member of another system
            candidates.append(star)

        def predicted_at_epoch(ra: float, decl: float, star: StarDescriptor) -> Tuple[float, float]:
            """
            Move a predicted position at the Hipparcos epoch, with the system's proper motion, to the epoch of the
            catalogue which a record's position comes from. We compare positions at that epoch, rather than moving the
            record's position, since some records have no proper motion (e.g. some Tycho-1 entries).
            """
            epoch: float = position_epoch_by_source.get(star.source_pos, output_epoch)
            return propagate_position(ra=ra, decl=decl, pm_ra=double['pm_ra'], pm_dec=double['pm_dec'],
                                      years=epoch - hipparcos_epoch)

        def best_match(ra: float, decl: float, mag: float, tolerance: float,
                       exclude: Optional[StarDescriptor]) -> Optional[StarDescriptor]:
            """
            Find the record which best matches a predicted position (at the Hipparcos epoch) and magnitude.
            """
            best: Optional[StarDescriptor] = None
            best_sep: float = 1e9
            for star in candidates:
                if (exclude is not None) and (star.id == exclude.id):
                    continue
                if (star.ra is None) or (star.decl is None):
                    continue
                if (star.mag_reference is not None) and (abs(star.mag_reference - mag) > 1.5):
                    continue
                sep: float = angular_separation_arcsec(*predicted_at_epoch(ra, decl, star), star.ra, star.decl)
                # The Bright Star Catalogue gives positions to the nearest 0.1s of RA and 1 arcsec of Dec
                limit: float = max(tolerance, 3.) if star.source_pos == 'bright_stars' else tolerance
                if (sep < limit) and (sep < best_sep):
                    best, best_sep = star, sep
            return best

        # Component A. If there is no system record yet, the Hipparcos star is component A, since the Hipparcos
        # position is that of component A. Otherwise, look for the record at A's position.
        star_a: Optional[StarDescriptor]
        if system is None:
            star_a = hip_star
        else:
            star_a = best_match(a_ra, a_decl, mag_a, max(1., 0.4 * rho), None)
        star_b: Optional[StarDescriptor] = best_match(b_ra, b_decl, mag_b, max(1., 0.3 * rho), star_a)

        # A record for component B which sits on top of component A has a position measured from the blended light of
        # the pair (e.g. the two Tycho entries for gamma Cen, at the same position). Its position is replaced below.
        b_position_blended: bool = False
        if (star_a is not None) and (star_b is not None):
            sep_ab: float = angular_separation_arcsec(*position_at_epoch(star=star_a, epoch=output_epoch),
                                                      *position_at_epoch(star=star_b, epoch=output_epoch))
            b_position_blended = sep_ab < 0.3 * rho
        if (star_a is not None) and (star_b is None):
            # Look for a second record at A's position, with roughly B's brightness
            star_b = best_match(a_ra, a_decl, mag_b, max(1., 0.4 * rho), star_a)
            b_position_blended = star_b is not None

        # For close pairs, the catalogues sometimes contradict each other, e.g. giving the brighter component's
        # magnitude to the record at the fainter component's position (HIP 4962, Alrakis). If the system already has
        # two components close to the pair, but they don't match the Hipparcos solution, reuse them rather than add
        # two more: the brighter becomes A and the fainter B, with positions and magnitudes from the Hipparcos solution.
        repositioned: List[int] = []
        if (system is not None) and ((star_a is None) or (star_b is None)):
            nearby: List[StarDescriptor] = [
                star for star in candidates
                if (star.child_of == system.id) and (star.ra is not None) and (star.mag_reference is not None) and
                   (angular_separation_arcsec(*predicted_at_epoch(a_ra, a_decl, star), star.ra, star.decl) < rho + 2.)
            ]
            nearby.sort(key=lambda star: star.mag_reference)
            # Their magnitudes must agree with those Hipparcos gives for the two components
            if (len(nearby) >= 2) and (abs(nearby[0].mag_reference - mag_a) < 1.) and \
                    (abs(nearby[1].mag_reference - mag_b) < 1.):
                star_a, star_b = nearby[0], nearby[1]
                repositioned = [star_a.id, star_b.id]
                b_position_blended = False
                outcome("existing components rearranged to match Hipparcos")

        # If there is no system record yet, then create one, which takes the Hipparcos number from the Hipparcos star,
        # which becomes component A (unless another record is at A's position)
        if system is None:
            system = hip_star.copy().delete_catalogue_entries()
            system.names_hip_num = hip_star.names_hip_num
            system.names_ccdm = double['ccdm'] if double['n_sys'] <= 1 else double['ccdm'] + double['components']
            system.names_english = hip_star.names_english
            system.names_catalogue_ref = None  # Variable-star designations belong to the component
            system.mag_V = double['mag']
            system.mag_V_source = 'hipparcos'
            system.mag_G = system.mag_BP = system.mag_RP = None  # Gaia photometry belongs to one component
            system.mag_BT = system.mag_VT = None
            system.child_of = None
            hip_star.names_hip_num = None
            hip_star.names_english = None
            if not hip_star.has_valid_catalogue_id():
                # The Hipparcos number was the star's only catalogue ID; give it the CCDM designation of component A
                hip_star.names_ccdm = double['ccdm'] + double['components'][0]
            target.add_star(star_descriptor=hip_star)
            target.add_star(star_descriptor=system)
            outcome("system record created")
        elif not system.names_ccdm:
            system.names_ccdm = double['ccdm'] if double['n_sys'] <= 1 else double['ccdm'] + double['components']
            target.add_star(star_descriptor=system)

        # Component B is placed at the separation and position angle that Hipparcos gives, measured from the record we
        # have for component A, at the Hipparcos epoch. (The record for A may have a position from another catalogue:
        # for very bright stars, Gaia's positions can differ from Hipparcos's by several arcseconds, e.g. Castor A.)
        # We only do this if the record for A is at the Hipparcos position for A: for a pair of nearly equal stars, the
        # record we call A may be the star which Hipparcos calls B (e.g. gamma Ari).
        if (star_a is not None) and (star_a.ra is not None) and (star_a.decl is not None) and \
                (star_a.id not in repositioned) and \
                (angular_separation_arcsec(*predicted_at_epoch(a_ra, a_decl, star_a), star_a.ra, star_a.decl) <
                 max(1., 0.3 * rho)):
            a_record_ra, a_record_decl = position_at_epoch(star=star_a, epoch=hipparcos_epoch)
            b_ra, b_decl = propagate_position(ra=a_record_ra, decl=a_record_decl, pm_ra=rho * 1000 * sin(theta),
                                              pm_dec=rho * 1000 * cos(theta), years=1)

        # Link or create each component
        final_components: List[Tuple[StarDescriptor, float, float, float]] = []
        for letter, star, ra, decl, mag in ((double['components'][0], star_a, a_ra, a_decl, mag_a),
                                            (double['components'][-1], star_b, b_ra, b_decl, mag_b)):
            if star is None:
                created: StarDescriptor = new_component(double=double, ra=ra, decl=decl, mag=mag, letter=letter,
                                                        system=system)
                final_components.append((created, ra, decl, mag))
                outcome("component created from Hipparcos data")
                continue
            if star.id in ancestor_ids(system) + [system.id]:
                outcome("component skipped: it would contain its own system")
                continue
            changed: bool = False
            if star.child_of != system.id:
                star.child_of = system.id
                changed = True
                outcome("existing record linked as a component")
            if (star.source_pos == 'bright_stars') or (b_position_blended and star is star_b) or \
                    (star.id in repositioned):
                # Replace the Bright Star Catalogue's rounded position, or a position measured from the blended light
                # of the pair, or one which contradicts the Hipparcos solution, with the one computed from Hipparcos
                star.ra, star.decl = ra, decl
                star.source_pos = 'hipparcos'
                star.proper_motion = hypot(double['pm_ra'], double['pm_dec'])
                star.proper_motion_pa = (atan2(double['pm_ra'], double['pm_dec']) * 180 / pi + 720) % 360
                changed = True
                outcome("component position taken from Hipparcos")
            if changed:
                target.add_star(star_descriptor=star)
            final_components.append((star, ra, decl, mag))

        # The Bright Star Catalogue sometimes lists a component which we have already found under another catalogue
        # ID (e.g. zeta Ori B, both HR 1949 and TYC 4771-1188-2). Absorb such records into the component, if they
        # carry no conflicting catalogue IDs.
        used_ids: List[int] = [system.id] + [c[0].id for c in final_components]
        for star in candidates:
            if (star.id in used_ids) or (star.source_pos != 'bright_stars') or star.is_parent or star.immutable:
                continue
            for component, ra, decl, mag in final_components:
                comp_ra, comp_decl = predicted_at_epoch(ra, decl, star)
                if (angular_separation_arcsec(star.ra, star.decl, comp_ra, comp_decl) < 3.) and \
                        (star.mag_reference is not None) and (abs(star.mag_reference - mag) < 1.5) and \
                        not conflicting_catalogue_ids(star, component):
                    absorb_record(target=target, keeper=component, other=star)
                    used_ids.append(star.id)
                    outcome("duplicate Bright Star record absorbed into a component")
                    break

        # A component's record may carry the combined brightness of the pair, measured by a catalogue which didn't
        # resolve it (most often Tycho-2, for pairs closer than about 1 arcsec). If the components together come out
        # brighter than the system, give each component which is brighter than its expected magnitude the magnitude
        # we expect from the Hipparcos magnitude difference.
        component_mags: List[Optional[float]] = [c[0].mag_reference for c in final_components]
        if all(m is not None for m in component_mags):
            total: float = -2.5 * np.log10(sum(10 ** (-0.4 * m) for m in component_mags))
            if total < double['mag'] - 0.15:
                for component, ra, decl, mag in final_components:
                    if component.mag_reference < mag - 0.1:
                        component.mag_V = mag
                        component.mag_V_source = 'hipparcos'
                        component.mag_reference = component.reference_magnitude()
                        if component.mag_reference < mag - 0.1:
                            # The reference magnitude comes from Gaia photometry of the blend; use the component's
                            component.mag_G = component.mag_BP = component.mag_RP = None
                            component.mag_reference = component.reference_magnitude()
                        target.add_star(star_descriptor=component)
                        outcome("component magnitude separated from the combined magnitude")

    for key in sorted(outcomes.keys()):
        logging.info("-> {:60s} {:7,}".format(key, outcomes[key]))


def merge_duplicate_components(target: StarList) -> None:
    """
    Merge records which describe the same star, but which the matching by catalogue ID has left as separate records
    in a multiple-star system. This happens when catalogues disagree about which IDs belong to which star. Two cases:

    * a system whose only member is the system itself, e.g. 44 Cyg, which was split into a parent record and a child
      record at the same position, with the same brightness;
    * a member of a system which is also listed separately, e.g. epsilon^1 Lyr B, which is both a child of
      epsilon^1 Lyr (from its Tycho ID) and a star in its own right (from its Bright Star and HD numbers).

    Two records are only merged if they lie within 2 arcseconds, are within 0.3 magnitudes, and carry no conflicting
    catalogue IDs. The last condition keeps genuine close pairs apart, whose components have different HD or Tycho
    numbers. The merged record takes the data of the child record (which comes from the more recent catalogue), with
    the other record's data filling any gaps.

    :param target:
        The list of stars we are populating.
    :return:
        None
    """

    position_tolerance: Final[float] = 2. / 3600  # degrees
    mag_tolerance: Final[float] = 0.3

    def conflicting_ids(a: StarDescriptor, b: StarDescriptor) -> bool:
        """
        Check whether two stars have different IDs in the same catalogue, which means they are different stars.
        """
        for catalogue in ('edr3', 'tyc', 'hip', 'hd', 'nsv', 'bs'):
            a_ref = a.get_catalogue_name(catalogue=catalogue)
            b_ref = b.get_catalogue_name(catalogue=catalogue)
            if (a_ref is not None) and (b_ref is not None) and (a_ref != b_ref):
                return True
        return False

    def same_star(a: StarDescriptor, b: StarDescriptor) -> bool:
        """
        Check whether two records look like the same star.
        """
        if a.immutable or b.immutable:
            return False
        if None in (a.ra, a.decl, a.mag_reference, b.ra, b.decl, b.mag_reference):
            return False
        return ((a.angular_separation(other=b) < position_tolerance) and
                (abs(a.mag_reference - b.mag_reference) < mag_tolerance) and
                not conflicting_ids(a, b))

    def fold(identity: StarDescriptor, base: StarDescriptor, overlay: StarDescriptor,
             discard: StarDescriptor) -> None:
        """
        Merge two records into one. The merged record has the database ID and place in the hierarchy of <identity>,
        and the data of <overlay>, with any gaps filled from <base>. The record <discard> is deleted, and any members
        of it are moved into the merged record.
        """
        merged: StarDescriptor = base.copy()
        merged.merge_new_data(new_star=overlay)
        merged.adopt_id_from(old_star=identity)
        for member in list(target.star_db.search(child_of=discard.id)):
            member.child_of = identity.id
            target.star_db.update_star(s=member)
        target.star_db.delete_star(s=discard)
        target.add_star(star_descriptor=merged)
        if emit_debugging(star_list=[identity, base, overlay, merged]):
            logging.info("Merged duplicate records <{}> and <{}> into <{}>".format(base, overlay, merged))

    total_systems_collapsed: int = 0
    total_duplicates_merged: int = 0

    # Merging can leave a new system with only one member, so repeat until nothing changes
    for iteration in range(5):
        systems_collapsed: int = 0
        duplicates_merged: int = 0
        for child_id in [s.id for s in target.star_db.search(has_parent=True)]:
            children: List[StarDescriptor] = list(target.star_db.search(star_id=child_id))
            if len(children) == 0:
                continue  # Already merged away
            child: StarDescriptor = children[0]
            parents: List[StarDescriptor] = list(target.star_db.search(star_id=child.child_of))
            if len(parents) == 0:
                continue
            parent: StarDescriptor = parents[0]

            # Case 1: a system whose only member is the system itself
            if (len(list(target.star_db.search(child_of=parent.id))) == 1) and same_star(parent, child):
                fold(identity=parent, base=parent, overlay=child, discard=child)
                systems_collapsed += 1
                continue

            # Case 2: a member of a system which is also listed as a star in its own right
            if None in (child.ra, child.decl, child.mag_reference):
                continue
            duplicates: List[StarDescriptor] = [
                s for s in target.star_db.search_by_position(
                    ra=child.ra, decl=child.decl, mag=child.mag_reference,
                    position_tolerance=position_tolerance, mag_tolerance=mag_tolerance)
                if (s.id != child.id) and (s.child_of is None) and (not s.is_parent) and same_star(s, child)
            ]
            if len(duplicates) == 1:
                fold(identity=child, base=duplicates[0], overlay=child, discard=duplicates[0])
                duplicates_merged += 1

        total_systems_collapsed += systems_collapsed
        total_duplicates_merged += duplicates_merged
        if systems_collapsed + duplicates_merged == 0:
            break

    logging.info("-> Collapsed {:,} systems with only one member; merged {:,} duplicate members of systems.".format(
        total_systems_collapsed, total_duplicates_merged))


def read_manual_entries() -> Tuple[StarList, str]:
    """
    Read stars with hard-coded catalogue entries

    :return:
        The list of stars we have read , The source string for the catalogue we read.
    """

    output: StarList = StarList(require_unique_ids=False)

    star_name_converter: StarNameConversion = StarNameConversion()

    # Read stars with hard-coded catalogue entries
    logging.info("Reading stars with hard-coded catalogue entries...")
    source: str = "manual"
    input_catalogue_path: Final[str] = os.path.join(input_path, "brightStars/manual_entries.txt")
    for line in open(input_catalogue_path, "rt"):
        # Ignore comment lines
        if line.startswith("#") or (len(line.strip()) == 0):
            continue

        # Create star descriptor
        star: StarDescriptor = StarDescriptor()
        star.immutable = True

        # Read catalogue entries
        words = line.split()
        bayer_letter: Optional[str] = words[0] if words[0] != '-' else None
        bayer_letter_num: Optional[int] = int(words[1]) if words[1] != '-' else None
        star.names_const = words[2] if words[2] != '-' else None
        star.names_flamsteed_number = int(words[3]) if words[3] != '-' else None
        star.names_bs_num = int(words[4]) if words[4] != '-' else None
        star.names_nsv_num = int(words[5]) if words[5] != '-' else None
        star.names_hd_num = int(words[6]) if words[6] != '-' else None
        star.names_hip_num = int(words[7]) if words[7] != '-' else None
        star.names_tycho_id = words[8] if words[8] != '-' else None
        star.names_edr3_id = words[9] if words[9] != '-' else None

        if words[10] != '-':
            star.add_english_name(new_name=words[10])

        if bayer_letter is not None:
            assert bayer_letter in star_name_converter.greek_alphabet_tex_lookup
            greek_letter = star_name_converter.greek_alphabet_tex_lookup[bayer_letter]
            if bayer_letter_num is not None:
                greek_letter += "^{}".format(bayer_letter_num)
            star.names_bayer_letter = greek_letter

        star.is_variable = (star.names_nsv_num is not None)

        # Ensure this star is recorded in the output catalogue
        output.add_star(star_descriptor=star)

    logging.info("-> Read {:,} stars.".format(len(output)))
    return output, source


def read_from_ybsc() -> Tuple[StarList, str]:
    """
    Read stars from Yale Bright Star Catalogue.

    :return:
        The list of stars we have read , The source string for the catalogue we read.
    """

    output: StarList = StarList(require_unique_ids=False)

    star_name_converter: StarNameConversion = StarNameConversion()

    # Read stars from Bright Star Catalogue
    logging.info("Reading data from Yale Bright Star Catalogue...")
    source: str = "bright_stars"
    rejection_count: int = 0
    ybsc_path: Final[str] = os.path.join(input_path, "brightStars/catalog.gz")
    for line in gzip.open(ybsc_path, "rt"):
        bs_number: Optional[int] = None
        hd_number: Optional[int] = None
        try:
            bs_number: int = int(line[0:4])
            ra_hours: float = float(line[75:77])
            ra_minutes: float = float(line[77:79])
            ra_seconds: float = float(line[79:83])
            decl_degrees: float = float(line[84:86])
            decl_minutes: float = float(line[86:88])
            decl_seconds: float = float(line[88:90])
            decl_sign: str = line[83]
            mag: float = float(line[102:107])
            variability: str = line[51:60].strip().split('/')[0]
            if variability and (variability[-1] == '?'):
                variability = ""  # Clear variability flag if uncertain
            if bs_number in ybsc_misattributed_variables:
                variability = ""  # The variable star is a different component of this system
            ra: float = (ra_hours + ra_minutes / 60 + ra_seconds / 3600)  # hours, J2000
            decl: float = (decl_degrees + decl_minutes / 60 + decl_seconds / 3600)  # degrees, J2000
            if decl_sign == '-':
                decl *= -1
        except ValueError:
            logging.info("Rejecting HR {:d}".format(bs_number))
            rejection_count += 1
            continue

        try:
            hd_number = int(line[25:31])
        except ValueError:
            pass

        # Flamsteed number of star
        flamsteed_number: Optional[int] = None
        try:
            flamsteed_number = int(line[4:7])
        except ValueError:
            pass

        bayer_letter: str = line[7:10].strip()  # Bayer letter of star, e.g. "Alp"
        bayer_const: str = line[11:14].strip()  # Constellation abbreviation, e.g. "Peg"
        bayer_letter_num: str = line[10]  # Number which goes after Bayer letter, for example Alpha-2

        # Variable star ID may be an NSV number, a designation e.g. PV Cep, or a Bayer letter (which we ignore)
        nsv_number: Optional[int] = None
        if variability.isdigit():
            nsv_number = int(variability)

        # Create star descriptor
        star: StarDescriptor = StarDescriptor()
        star.names_hd_num = hd_number
        star.names_bs_num = bs_number
        star.names_nsv_num = nsv_number

        if bayer_letter in star_name_converter.greek_alphabet_tex_lookup:
            greek_letter = star_name_converter.greek_alphabet_tex_lookup[bayer_letter]
            if bayer_letter_num in '123456789':
                greek_letter += "^{}".format(bayer_letter_num)
            star.names_bayer_letter = greek_letter
            star.names_const = bayer_const
        if flamsteed_number is not None:
            star.names_flamsteed_number = flamsteed_number

        # Variable star ID may be an NSV number, a designation e.g. PV Cep, or a Bayer designation (which we ignore).
        # A Bayer designation may lack the star's superscript (e.g. "Gam Ari" for gamma^2 Ari), so we recognise it by
        # its Greek letter rather than comparing it with the star's own designation.
        variability_is_bayer: bool = bool(variability) and (
                re.sub('[0-9]', '', variability.split()[0]) in star_name_converter.greek_alphabet_tex_lookup)
        if (not variability.isdigit()) and (
                variability and not variability_is_bayer and
                (re.sub(' ', '', variability) != re.sub(' ', '', line[7:14].strip())) and
                (variability.lower() != 'var')):
            star.add_catalogue_name(new_name=variability)

        # Record this star's position and brightness
        star.ra = ra * 180 / 12
        star.decl = decl
        star.source_pos = source
        star.mag_V = mag
        star.mag_V_source = source
        star.is_variable = bool(variability)

        # Ensure this star is recorded in the output catalogue
        output.add_star(star_descriptor=star)

    logging.info("-> Read {:,} stars; rejected {:,} stars.".format(len(output), rejection_count))
    return output, source


def read_from_hipparcos() -> Tuple[StarList, str]:
    """
    Read stars from Hipparcos Catalogue.

    :return:
        The list of stars we have read , The source string for the catalogue we read.
    """

    output: StarList = StarList(require_unique_ids=False)

    # Read data from Hipparcos catalogue
    logging.info("Reading Hipparcos catalogue...")
    source: str = "hipparcos"
    rejection_count: int = 0
    tycho1_path: Final[str] = os.path.join(input_path, "tycho1/hip_main.dat.gz")
    for line in gzip.open(tycho1_path, "rt"):
        hipparcos_num: Optional[int] = None
        hd_number: Optional[int] = None
        parallax: Optional[float] = None
        parallax_error: Optional[float] = None
        mag_bv: Optional[float] = None
        proper_motion: Optional[float] = None
        proper_motion_pa: Optional[float] = None

        try:
            hipparcos_num: int = int(line[2:14])
            mag: float = float(line[41:46])
            ra: float = float(line[51:63])  # degrees, J2000 (but proper motion for epoch 1991.25)
            decl: float = float(line[64:76])  # degrees, J2000 (but proper motion for epoch 1991.25)
        except ValueError:
            # logging.info("Rejecting HIP {:d}".format(hipparcos_num))
            rejection_count += 1
            continue

        try:
            mag_bt: Optional[float] = float(line[217:223])
        except ValueError:
            mag_bt = None

        try:
            mag_vt: Optional[float] = float(line[230:236])
        except ValueError:
            mag_vt = None

        try:
            mag_bv: Optional[float] = float(line[245:251])
        except ValueError:
            mag_bv = None

        try:
            hd_number = int(line[390:396])
        except ValueError:
            pass

        try:
            parallax = float(line[79:86])
            parallax_error = float(line[119:125])
        except ValueError:
            pass

        try:
            pm_ra = float(line[87:95])  # Proper motion mu_alpha.cos(delta), ICRS
            pm_dec = float(line[96:104])
            proper_motion = hypot(pm_ra, pm_dec)
            proper_motion_pa = (atan2(pm_ra, pm_dec) * 180 / pi + 720) % 360
        except ValueError:
            pass

        # Create star descriptor
        star: StarDescriptor = StarDescriptor()
        star.names_hd_num = hd_number
        star.names_hip_num = hipparcos_num

        # Record this star's position and parallax
        star.ra = ra  # degrees, J2000
        star.decl = decl  # degrees, J2000
        star.source_pos = source
        if parallax and (parallax_error < parallax * maximum_allowed_parallax_error):
            star.parallax = parallax
            star.source_par = source
        if proper_motion:
            star.proper_motion = proper_motion
            star.proper_motion_pa = proper_motion_pa

        # Record this star's brightness
        star.mag_V = mag
        star.mag_V_source = source
        if mag_bt is not None:
            star.mag_BT = mag_bt
            star.mag_BT_source = source
        if mag_vt is not None:
            star.mag_VT = mag_vt
            star.mag_VT_source = source
        if mag_bv is not None:
            star.color_bv = mag_bv

        # Ensure this star is recorded in the output catalogue
        output.add_star(star_descriptor=star)

    logging.info("-> Read {:,} stars; rejected {:,} stars.".format(len(output), rejection_count))
    return output, source


def read_from_tycho_1() -> Tuple[StarList, str]:
    """
    Read stars from Tycho 1 Catalogue.

    :return:
        The list of stars we have read , The source string for the catalogue we read.
    """

    output: StarList = StarList(require_unique_ids=False)

    # Read data from Tycho 1 catalogue (this contains Henry Draper numbers, missing from Tycho 2)
    logging.info("Reading Tycho 1 catalogue...")
    source: str = "tycho1"
    rejection_count: int = 0
    tycho1_path: Final[str] = os.path.join(input_path, "tycho1/tyc_main.dat")
    with open(tycho1_path, "rt") as f_in:
        for line in f_in:
            hipparcos_num: Optional[int] = None
            hd_number: Optional[int] = None
            tycho_id: Optional[str] = None
            parallax: Optional[float] = None
            parallax_error: Optional[float] = None
            mag_bv: Optional[float] = None
            proper_motion: Optional[float] = None
            proper_motion_pa: Optional[float] = None

            try:
                tycho_id: str = "{:d}-{:d}-{:d}".format(int(line[2:6]), int(line[6:12]), int(line[13]))
                ra: float = float(line[51:63])  # degrees, J2000 (but proper motion for epoch 1991.25)
                decl: float = float(line[64:76])  # degrees, J2000 (but proper motion for epoch 1991.25)
                mag: float = float(line[41:46])
            except ValueError:
                # logging.info("Rejecting Tycho ID {}".format(tycho_id))
                rejection_count += 1
                continue
            try:
                mag_bv = float(line[245:251])
            except ValueError:
                # Most entries without a colour measure the blended light of a close pair, under the pair's
                # Hipparcos or HD number (e.g. TYC 1209-1835-1, gamma Ari); we skip those. But some are single stars
                # which no other catalogue we read lists, e.g. Castor C (YY Gem), which have neither number. Those
                # which Gaia doesn't confirm are removed later (see <remove_unconfirmed_tycho_1_stars>).
                if line[210:216].strip() or line[309:315].strip():
                    rejection_count += 1
                    continue
            try:
                parallax = float(line[79:86])
                parallax_error = float(line[119:125])
            except ValueError:
                pass

            try:
                pm_ra: float = float(line[87:95])  # Proper motion mu_alpha.cos(delta), ICRS
                pm_dec: float = float(line[96:104])
                proper_motion = hypot(pm_ra, pm_dec)
                proper_motion_pa = (atan2(pm_ra, pm_dec) * 180 / pi + 720) % 360
            except ValueError:
                pass

            try:
                hd_number = int(line[309:315])
            except ValueError:
                pass

            try:
                hipparcos_num = int(line[210:216])
            except ValueError:
                pass

            # Create star descriptor
            star: StarDescriptor = StarDescriptor()
            star.names_hd_num = hd_number
            star.names_hip_num = hipparcos_num
            star.names_tycho_id = tycho_id

            # Record this star's position and parallax
            star.ra = ra
            star.decl = decl
            star.source_pos = source
            if parallax is not None and (parallax_error < parallax * maximum_allowed_parallax_error):
                star.parallax = parallax
                star.source_par = source
            if proper_motion:
                star.proper_motion = proper_motion
                star.proper_motion_pa = proper_motion_pa

            # Record this star's brightness
            star.mag_V = mag
            star.mag_V_source = source
            star.color_bv = mag_bv

            # Ensure this star is recorded in the output catalogue
            output.add_star(star_descriptor=star)

    logging.info("-> Read {:,} stars; rejected {:,} stars.".format(len(output), rejection_count))
    return output, source


def read_from_tycho_2() -> Tuple[StarList, str]:
    """
    Read stars from Tycho 2 Catalogue.

    :return:
        The list of stars we have read , The source string for the catalogue we read.
    """

    output: StarList = StarList(require_unique_ids=False)

    # Read data from Tycho 2 catalogue
    logging.info("Reading Tycho 2 catalogue...")
    source: str = "tycho2"
    rejection_count: int = 0
    tycho2_path: Final[str] = os.path.join(input_path, "tycho2/tyc2.dat.*.gz")
    for filename in glob.glob(tycho2_path):
        for line in gzip.open(filename, "rt"):
            hipparcos_num: Optional[int] = None
            tycho_id: Optional[str] = None
            proper_motion: Optional[float] = None
            proper_motion_pa: Optional[float] = None

            try:
                tycho_id: str = "{:d}-{:d}-{:d}".format(int(line[0:4]), int(line[5:10]), int(line[11]))
                ra: float = float(line[15:27])  # degrees, ICRS, mean position at epoch J2000
                decl: float = float(line[28:40])  # degrees, ICRS, mean position at epoch J2000
                mag_bt: float = float(line[110:116])
                mag_vt: float = float(line[123:129])
                mag: float = mag_vt - 0.090 * (
                        mag_bt - mag_vt)  # Johnson V-band; see http://heasarc.nasa.gov/W3Browse/all/tycho2.html
                mag_bv: float = 0.850 * (mag_bt - mag_vt)  # B-V colour
            except ValueError:
                # logging.info("Rejecting Tycho ID {}".format(tycho_id))
                rejection_count += 1
                continue
            try:
                hipparcos_num = int(line[142:148])
            except ValueError:
                pass

            try:
                pm_ra: float = float(line[41:48])  # Proper motion mu_alpha.cos(delta), mas/yr
                pm_dec: float = float(line[49:56])  # mas/yr
                proper_motion = hypot(pm_ra, pm_dec)
                proper_motion_pa = (atan2(pm_ra, pm_dec) * 180 / pi + 720) % 360
            except ValueError:
                pass

            # Create star descriptor
            star: StarDescriptor = StarDescriptor()
            star.names_hip_num = hipparcos_num
            star.names_tycho_id = tycho_id

            # Record this star's position and parallax
            star.ra = ra
            star.decl = decl
            star.source_pos = source
            if proper_motion:
                star.proper_motion = proper_motion
                star.proper_motion_pa = proper_motion_pa

            # Record this star's brightness
            star.mag_V = mag
            star.mag_V_source = source
            star.mag_BT = mag_bt
            star.mag_BT_source = source
            star.mag_VT = mag_vt
            star.mag_VT_source = source
            star.color_bv = mag_bv

            # Ensure this star is recorded in the output catalogue
            output.add_star(star_descriptor=star)

    logging.info("-> Read {:,} stars; rejected {:,} stars.".format(len(output), rejection_count))
    return output, source


def read_from_hipparcos_new() -> Tuple[StarList, str]:
    """
    Read stars from Hipparcos new reduction catalogue.

    :return:
        The list of stars we have read , The source string for the catalogue we read.
    """

    output: StarList = StarList(require_unique_ids=False)

    # Read data from Hipparcos new reduction
    logging.info("Reading Hipparcos new reduction catalogue...")
    source: str = "hipparcos_new"
    rejection_count: int = 0
    hipparcos_path: Final[str] = os.path.join(input_path, "hipparcosNewReduction/hip2.dat.gz")
    for line in gzip.open(hipparcos_path, "rt"):
        hipparcos_num: Optional[int] = None
        parallax: Optional[float] = None
        parallax_error: Optional[float] = None
        mag_bv: Optional[float] = None
        proper_motion: Optional[float] = None
        proper_motion_pa: Optional[float] = None

        try:
            hipparcos_num = int(line[0:6])
        except ValueError:
            pass

        try:
            parallax = float(line[43:50])
            parallax_error = float(line[83:89])
        except ValueError:
            pass

        try:
            pm_ra: float = float(line[51:59])  # Proper motion mu_alpha.cos(delta), ICRS
            pm_dec: float = float(line[60:68])
            proper_motion = hypot(pm_ra, pm_dec)
            proper_motion_pa = (atan2(pm_ra, pm_dec) * 180 / pi + 720) % 360
        except ValueError:
            pass

        # Create star descriptor
        star: StarDescriptor = StarDescriptor()
        star.names_hip_num = hipparcos_num

        if parallax and (parallax_error < parallax * maximum_allowed_parallax_error):
            star.parallax = parallax
            star.source_par = source
        if proper_motion:
            star.proper_motion = proper_motion
            star.proper_motion_pa = proper_motion_pa

        # Ensure this star is recorded in the output catalogue
        output.add_star(star_descriptor=star)

    logging.info("-> Read {:,} stars; rejected {:,} stars.".format(len(output), rejection_count))
    return output, source


def tycho_component(tycho_id: Optional[str]) -> int:
    """
    Return the component number of a Tycho ID, e.g. 2 for "8153-4761-2".

    :param tycho_id:
        The Tycho ID.
    :return:
        The component number; a large number if there is none.
    """
    try:
        return int(tycho_id.split("-")[-1])
    except (AttributeError, ValueError):
        return 999


def read_from_gaia_edr3() -> Tuple[StarList, str]:
    """
    Read stars from Gaia EDR 3 Catalogue.

    :return:
        The list of stars we have read , The source string for the catalogue we read.
    """

    output: StarList = StarList(require_unique_ids=False)

    # Read data from Gaia EDR3
    logging.info("Reading Gaia EDR3 catalogue...")
    source: str = "gaia_edr3"
    rejection_count: int = 0
    duplicate_count: int = 0
    edr3_path: Final[str] = os.path.join(input_path, "gaiaEDR3/*.csv.gz")
    for filename in sorted(glob.glob(edr3_path)):
        logging.info("Reading file <{}>...".format(filename))
        columns: Optional[List[str]] = None  # Read column headings from first line of CSV file
        file_item_count: int = 0
        previous_edr3_id: Optional[str] = None
        previous_star: Optional[StarDescriptor] = None
        for line in gzip.open(filename, "rt"):
            hipparcos_num: Optional[int] = None
            parallax: Optional[float] = None
            parallax_error: Optional[float] = None
            proper_motion: Optional[float] = None
            proper_motion_pa: Optional[float] = None

            # First line contains column headings
            if columns is None:
                columns = line.strip().split(",")
                continue

            # Read data lines
            file_item_count += 1
            words = line.strip().split(",")
            try:
                ra: float = float(words[columns.index("ra")])
                decl: float = float(words[columns.index("dec")])
                g_mag: float = float(words[columns.index("phot_g_mean_mag")])
                edr3_id: Optional[str] = words[columns.index("source_id")]
                tycho_id: Optional[str] = words[columns.index("tycho")]
            except ValueError:
                # Ignore lines with missing fields
                continue

            # Our extract of Gaia EDR3 lists 7,191 sources twice, on consecutive lines, once for each of two Tycho IDs
            # they were cross-matched with (e.g. B Vel, with 8153-4761-1 and 8153-4761-2). A second copy of the same
            # star would look like a second member of a multiple-star system, so we keep one copy, with the Tycho ID
            # with the lowest component number. That is almost always the star listed in the Tycho catalogues; the
            # other ID usually isn't in them at all. The two lines are not in a consistent order.
            if (edr3_id == previous_edr3_id) and (previous_star is not None):
                duplicate_count += 1
                tycho_id = tycho_id.strip() if tycho_id else ""
                if tycho_id and (tycho_component(tycho_id) < tycho_component(previous_star.names_tycho_id)):
                    previous_star.names_tycho_id = tycho_id
                    output.star_db.update_star(s=previous_star)
                continue
            previous_edr3_id = edr3_id

            try:
                hipparcos_num = int(words[columns.index("hipparcos")])
            except ValueError:
                pass

            try:
                parallax = float(words[columns.index("parallax")])
                parallax_error = float(words[columns.index("parallax_error")])
            except ValueError:
                parallax = None
                parallax_error = None

            try:
                pm_ra: float = float(words[columns.index("pmra")])
                pm_dec: float = float(words[columns.index("pmdec")])
                proper_motion: Optional[float] = hypot(pm_ra, pm_dec)
                proper_motion_pa: Optional[float] = (atan2(pm_ra, pm_dec) * 180 / pi + 720) % 360
            except ValueError:
                proper_motion = None
                proper_motion_pa = None

            # Create star descriptor
            star: StarDescriptor = StarDescriptor()
            if hipparcos_num is not None and hipparcos_num > 0:
                star.names_hip_num = hipparcos_num
            if tycho_id is not None and len(tycho_id.strip()) > 0:
                star.names_tycho_id = tycho_id.strip()
            if edr3_id is not None and len(edr3_id.strip()) > 0:
                star.names_edr3_id = edr3_id

            # Record this star's position and parallax
            star.ra = ra  # degrees, J2000
            star.decl = decl  # degrees, J2000
            star.source_pos = source
            if parallax is not None and (parallax_error < parallax * maximum_allowed_parallax_error):
                star.parallax = parallax
                star.source_par = source
            if proper_motion is not None:
                star.proper_motion = proper_motion
                star.proper_motion_pa = proper_motion_pa

            # Record this star's brightness
            try:
                mag = float(words[columns.index("phot_g_mean_mag")])
                if mag:
                    star.mag_G = mag
                    star.mag_G_source = source
            except ValueError:
                pass

            try:
                mag = float(words[columns.index("phot_bp_mean_mag")])
                if mag:
                    star.mag_BP = mag
                    star.mag_BP_source = source
            except ValueError:
                pass

            try:
                mag = float(words[columns.index("phot_rp_mean_mag")])
                if mag:
                    star.mag_RP = mag
                    star.mag_RP_source = source
            except ValueError:
                pass

            # Ensure this star is recorded in the output catalogue
            output.add_star(star_descriptor=star)
            previous_star = star

    logging.info("-> Read {:,} stars; rejected {:,} stars; skipped {:,} repeated sources.".format(
        len(output), rejection_count, duplicate_count))
    return output, source


def read_bayer_flamsteed_cross_index(star_data: StarList) -> None:
    """
    Read cross-matches between the Bayer and Flamsteed catalogues.

    :param star_data:
        The list of stars we merge new entries into.
    :return:
        None
    """
    star_name_converter: StarNameConversion = StarNameConversion()

    # Read the Bayer / Flamsteed cross-index
    logging.info("-> Total of {:,} stars in database.".format(len(star_data)))
    logging.info("-> Total of {:,} Bayer letters in database.".format(star_data.count_stars_with_bayer_letters()))
    logging.info("-> Total of {:,} Flamsteed numbers in database.".format(
        star_data.count_stars_with_flamsteed_numbers()))
    logging.info("Reading Cross Index catalogue...")

    rejection_count: int = 0
    total_count: int = 0
    catalog_path: Final[str] = os.path.join(input_path, "bayerAndFlamsteed/catalog.dat")
    with open(catalog_path, "rt") as f_in:
        for line in f_in:
            total_count += 1
            hd_number: Optional[int] = None
            flamsteed_number: Optional[int] = None
            try:
                hd_number: Optional[int] = int(line[0:6])
                bayer_letter: str = line[68:71].strip()  # Bayer letter of star, e.g. "Alp"
                bayer_const: str = line[74:77].strip()  # Constellation abbreviation, e.g. "Peg"
                bayer_letter_num: str = line[71:73].strip()  # Number which goes after Bayer letter, for example Alpha-2
                try:
                    flamsteed_number: Optional[int] = int(line[64:67].strip())
                except ValueError:
                    flamsteed_number = None

                # Some stars are listed as c01 rather than "c  01"
                if (bayer_letter_num == "") and (len(bayer_letter) > 2) and (bayer_letter[-2] == "0"):
                    bayer_letter_num = bayer_letter[-2:]
                    bayer_letter = bayer_letter[:-2]
            except ValueError:
                logging.info("Rejecting HD {}".format(hd_number))
                rejection_count += 1
                continue

            # See if we can match this star to a known HD entry
            if hd_number is not None:
                matches: List[StarDescriptor] = list(star_data.lookup_by_hd_num(hd_num=hd_number))
                if len(matches) > 0:
                    star: StarDescriptor = matches[0]
                else:
                    logging.info("Could not match HD {}".format(hd_number))
                    rejection_count += 1
                    continue

            # Look up existing Bayer letter, if any
            bayer_letter_old: Optional[str] = star.names_bayer_letter

            # Look up existing Flamsteed number, if any
            flamsteed_number_old: Optional[int] = star.names_flamsteed_number

            if bayer_letter:
                if bayer_letter in star_name_converter.greek_alphabet_tex_lookup:
                    greek_letter: str = star_name_converter.greek_alphabet_tex_lookup[bayer_letter]
                else:
                    greek_letter = bayer_letter
                if bayer_letter_num:
                    greek_letter += "^{:d}".format(int(bayer_letter_num))
                if bayer_letter_old and (bayer_letter_old != greek_letter):
                    if len(bayer_letter_old) >= len(greek_letter):
                        logging.info("Warning, ignoring new Bayer designation <{}> for <{}> {} (HD {:d})"
                                     .format(greek_letter, bayer_letter_old, bayer_const, hd_number))
                        continue
                    else:
                        logging.info("Warning, changing Bayer designation from <{}> to <{}> {} (HD {:d})"
                                     .format(bayer_letter_old, greek_letter, bayer_const, hd_number))

                star.names_bayer_letter = greek_letter
                star.names_const = bayer_const

            if flamsteed_number:
                if flamsteed_number_old and (flamsteed_number_old != flamsteed_number):
                    logging.info("Warning, changing Flamsteed designation from <{}> to <{}> {}"
                                 .format(flamsteed_number_old, flamsteed_number, bayer_const))
                star.names_flamsteed_number = flamsteed_number
                star.names_const = bayer_const

            # Update star in the database
            if star is not None:
                star_data.add_star(star_descriptor=star)

    logging.info("-> Total of {:,} Bayer letters in database.".format(star_data.count_stars_with_bayer_letters()))
    logging.info("-> Total of {:,} Flamsteed numbers in database.".format(
        star_data.count_stars_with_flamsteed_numbers()))
    logging.info("-> Total of {:,} stars in database.".format(len(star_data)))
    logging.info("-> Rejected {:,} / {:,} new catalogue entries.".format(rejection_count, total_count))


def outermost_system(star_data: StarList, star: StarDescriptor) -> Optional[StarDescriptor]:
    """
    Find the outermost multiple-star system that a star belongs to.

    :param star_data:
        The list of stars.
    :param star:
        The star whose system we are to find.
    :return:
        The outermost system, or None if the star is not a member of a multiple-star system.
    """
    system: Optional[StarDescriptor] = None
    seen: List[int] = []
    parent_id: Optional[int] = star.child_of
    while (parent_id is not None) and (parent_id not in seen):
        seen.append(parent_id)
        parents: List[StarDescriptor] = list(star_data.star_db.search(star_id=parent_id))
        if len(parents) == 0:
            break
        system = parents[0]
        parent_id = system.child_of
    return system


def read_hipparcos_ccdm() -> Dict[int, str]:
    """
    Read the CCDM designations of the Hipparcos stars which belong to multiple-star systems.

    :return:
        Dictionary of {Hipparcos number: CCDM designation}
    """
    output: Dict[int, str] = {}
    hipparcos_path: Final[str] = os.path.join(input_path, "tycho1/hip_main.dat.gz")
    for line in gzip.open(hipparcos_path, "rt"):
        f: List[str] = [item.strip() for item in line.split("|")]
        if (len(f) > 55) and f[55]:
            try:
                output[int(f[1])] = f[55]
            except ValueError:
                pass
    return output


def ccdm_style_designation(ra: float, decl: float) -> str:
    """
    Make a designation for a multiple-star system in the style of the CCDM catalogue, from its J2000 position, e.g.
    "11182+3132" for RA 11h 18.2m, Dec +31 deg 32'.

    :param ra:
        Right ascension, degrees
    :param decl:
        Declination, degrees
    :return:
        Designation
    """
    ra_tenths_of_minutes: int = int(floor(ra / 15 * 600)) % (24 * 600)
    decl_minutes: int = int(floor(abs(decl) * 60))
    return "{:02d}{:02d}{:01d}{}{:02d}{:02d}".format(ra_tenths_of_minutes // 600, (ra_tenths_of_minutes // 10) % 60,
                                                    ra_tenths_of_minutes % 10, "-" if decl < 0 else "+",
                                                    decl_minutes // 60, decl_minutes % 60)


def group_designated_systems(star_data: StarList) -> None:
    """
    The Bright Star Catalogue lists the components of many naked-eye double stars separately, with the same Bayer
    letter or Flamsteed number (e.g. delta Ser, xi UMa, the three stars of beta Mon). Where Hipparcos didn't resolve
    them itself, nothing else ties them together. Group records with exactly the same designation, within 60
    arcseconds of each other, into a multiple-star system. If none of them is already a system, we create a system
    record, whose catalogue ID is the CCDM designation of the Hipparcos star among them. If none has one (e.g. xi UMa,
    which Hipparcos gives no position for), we make a designation in the same way as the CCDM does, from the J2000
    position of the brightest member: RA in hours, minutes and tenths, and Dec in degrees and minutes.

    :param star_data:
        The list of stars.
    :return:
        None
    """
    max_separation: Final[float] = 60.  # arcsec
    ccdm_of_hip: Final[Dict[int, str]] = read_hipparcos_ccdm()
    groups_made: int = 0
    members_linked: int = 0

    # Group records by designation
    by_designation: Dict[Tuple, List[int]] = {}
    for row in star_data.star_db.db.execute("""
SELECT id, names_bayer_letter, names_flamsteed_number, names_const FROM stars
WHERE names_const IS NOT NULL AND (names_bayer_letter IS NOT NULL OR names_flamsteed_number IS NOT NULL);
""").fetchall():
        by_designation.setdefault((row['names_bayer_letter'], row['names_flamsteed_number'], row['names_const']),
                                  []).append(row['id'])

    for designation, star_ids in by_designation.items():
        if len(star_ids) < 2:
            continue

        # Work with the outermost system that each record belongs to
        units: Dict[int, StarDescriptor] = {}
        for star_id in star_ids:
            stars: List[StarDescriptor] = list(star_data.star_db.search(star_id=star_id))
            if not stars:
                continue
            unit: StarDescriptor = outermost_system(star_data=star_data, star=stars[0]) or stars[0]
            units[unit.id] = unit
        members: List[StarDescriptor] = [u for u in units.values()
                                         if (u.ra is not None) and (u.mag_reference is not None)]
        if (len(members) < 2) or any(u.immutable for u in members):
            continue

        # Keep the members within <max_separation> of the brightest
        members.sort(key=lambda u: u.mag_reference)
        brightest_position: Tuple[float, float] = position_at_epoch(star=members[0], epoch=output_epoch)
        members = [u for u in members
                   if angular_separation_arcsec(*brightest_position,
                                                *position_at_epoch(star=u, epoch=output_epoch)) < max_separation]
        if len(members) < 2:
            continue

        # The record for the whole system: an existing system among the members, or a new one
        systems: List[StarDescriptor] = [u for u in members if u.is_parent]
        if systems:
            system: StarDescriptor = systems[0]
        else:
            ccdm: Optional[str] = None
            for u in members:
                if u.names_hip_num in ccdm_of_hip:
                    ccdm = ccdm_of_hip[u.names_hip_num]
                    break
            if ccdm is None:
                ccdm = ccdm_style_designation(*brightest_position)
            if list(star_data.star_db.search(ccdm=ccdm)):
                continue
            system = members[0].copy().delete_catalogue_entries()
            system.names_ccdm = ccdm
            system.names_english = None
            system.names_bayer_letter = system.names_flamsteed_number = system.names_const = None
            system.mag_V = -2.5 * np.log10(sum(10 ** (-0.4 * u.mag_reference) for u in members))
            system.mag_V_source = 'bright_stars'
            system.mag_G = system.mag_BP = system.mag_RP = system.mag_BT = system.mag_VT = None
            system.child_of = None
            star_data.add_star(star_descriptor=system)
            groups_made += 1

        for u in members:
            if (u.id != system.id) and (u.child_of != system.id):
                u.child_of = system.id
                star_data.add_star(star_descriptor=u)
                members_linked += 1

    logging.info("-> Grouped stars with the same designation: created {:,} systems; linked {:,} members.".format(
        groups_made, members_linked))


def move_designations_to_systems(star_data: StarList) -> None:
    """
    A Bayer letter or Flamsteed number describes the star seen by eye, which is the whole multiple-star system, not
    one of its components. The Bright Star catalogue and the Bayer / Flamsteed cross-index sometimes attach them to a
    component, matched by its HD or HR number (e.g. HD 37742, the primary of zeta Ori). Move each such designation to
    the outermost system, if the system doesn't already have one, and remove it from the component if the system
    already has the same designation.

    Components whose Bayer letters carry a superscript (e.g. gamma^1 and gamma^2 Leo) keep their own letters. The
    system takes the letter without the superscript (gamma Leo), with the Flamsteed number they share (41 Leo).
    A component with a different designation from its system (e.g. 80 UMa within a system called zeta UMa) keeps it.

    :param star_data:
        The list of stars.
    :return:
        None
    """
    moved: int = 0
    removed: int = 0
    for star in list(star_data.star_db.search(has_parent=True)):
        if not star.names_const or not (star.names_bayer_letter or star.names_flamsteed_number):
            continue
        system: Optional[StarDescriptor] = outermost_system(star_data=star_data, star=star)
        if system is None:
            continue

        # Split a Bayer letter with a superscript into the letter and the number, e.g. "\\gamma^1"
        bayer: Optional[str] = star.names_bayer_letter
        bayer_base: Optional[str] = bayer.split("^")[0] if bayer else None
        has_superscript: bool = bool(bayer) and ("^" in bayer)

        has_designation: bool = bool(system.names_const and (system.names_bayer_letter or
                                                              system.names_flamsteed_number))
        if not has_designation:
            # Move the designation to the system
            system.names_bayer_letter = bayer_base
            system.names_flamsteed_number = star.names_flamsteed_number
            system.names_const = star.names_const
            star_data.add_star(star_descriptor=system)
            moved += 1
        elif star.names_const != system.names_const:
            continue

        if has_superscript and (bayer_base == system.names_bayer_letter):
            # The component keeps its own Bayer letter, but not a Flamsteed number which the system also has
            if star.names_flamsteed_number == system.names_flamsteed_number:
                star.names_flamsteed_number = None
                star_data.add_star(star_descriptor=star)
            continue
        if ((bayer is not None) and (bayer != system.names_bayer_letter)) or \
                ((star.names_flamsteed_number is not None) and
                 (star.names_flamsteed_number != system.names_flamsteed_number)):
            # A different designation, e.g. 80 UMa within zeta UMa
            continue
        if has_designation:
            removed += 1
        star.names_bayer_letter = star.names_flamsteed_number = star.names_const = None
        star_data.add_star(star_descriptor=star)
    logging.info("-> Moved {:,} Bayer / Flamsteed designations from components to their systems; removed {:,} "
                 "repeated on components.".format(moved, removed))


def assign_english_names(star_data: StarList) -> None:
    """
    Add the IAU's official names to the stars they belong to.

    Each name in the IAU list is matched to stars by its Hipparcos, HD and Bright Star (HR) numbers. For a multiple
    star, these may pick out both the whole system and one of its components (e.g. Alnitak: HIP 26727 is zeta Ori,
    the system, but HD 37742 is its primary component). The name goes on the outermost system that matches, so that
    observations of any component of the system are found under its name. These names never create new stars.

    :param star_data:
        The list of stars we add names to.
    :return:
        None
    """

    logging.info("Adding IAU names to stars...")
    star_names_path: Final[str] = os.path.join(input_path, "brightStars/starNames_iau.txt")
    names_added: int = 0
    names_unmatched: int = 0
    iau_names_given: Set[str] = set()

    def ancestor_ids(star: StarDescriptor) -> List[int]:
        """
        List the database IDs of the systems that a star belongs to, innermost first.
        """
        output: List[int] = []
        parent_id: Optional[int] = star.child_of
        while (parent_id is not None) and (parent_id not in output):
            output.append(parent_id)
            parents: List[StarDescriptor] = list(star_data.star_db.search(star_id=parent_id))
            parent_id = parents[0].child_of if parents else None
        return output

    with open(star_names_path, "rt") as f_in:
        for line in f_in:
            if (len(line) < 5) or (line[0] in '#$'):
                continue

            name: str = line[18:36].strip()
            hip_num: Optional[int] = None
            hd_num: Optional[int] = None
            bs_num: Optional[int] = None
            try:
                hip_num = int(line[90:].split()[0])
            except ValueError:
                pass
            try:
                hd_num = int(line[97:].split()[0])
            except ValueError:
                pass
            designation: str = line[36:49].strip()
            if designation.startswith("HR "):
                try:
                    bs_num = int(designation[3:])
                except ValueError:
                    pass

            # Names with no catalogue number are mostly exoplanet host stars, fainter than our catalogue goes
            if not (hip_num or hd_num or bs_num):
                continue

            # Find every star which matches any of this star's catalogue numbers
            candidates: Dict[int, StarDescriptor] = {}
            for matches in (star_data.lookup_by_hip_num(hip_num=hip_num) if hip_num else [],
                            star_data.lookup_by_hd_num(hd_num=hd_num) if hd_num else [],
                            star_data.lookup_by_bs_num(bs_num=bs_num) if bs_num else []):
                for match in matches:
                    candidates[match.id] = match

            if len(candidates) == 0:
                logging.info("Could not find a star for the IAU name <{}> (HIP {}, HD {}, HR {})".format(
                    name, hip_num, hd_num, bs_num))
                names_unmatched += 1
                continue

            # Discard any candidate which is a component of another candidate
            outermost: List[StarDescriptor] = [star for star in candidates.values()
                                               if not set(ancestor_ids(star)).intersection(candidates.keys())]
            outermost.sort(key=lambda s: s.mag_reference if s.mag_reference is not None else 99)
            if len(outermost) > 1:
                logging.info("IAU name <{}> matches unrelated stars {}; using the brightest".format(
                    name, "    ".join(str(s) for s in outermost)))
            star: StarDescriptor = outermost[0]

            # If the star is a member of a multiple-star system, the name belongs to the whole system (e.g. Sheliak:
            # HR 7106 is beta^1 Lyr, a member of the system grouped as beta Lyr), unless the system already has
            # another IAU name
            system: Optional[StarDescriptor] = outermost_system(star_data=star_data, star=star)
            if (system is not None) and not (system.names_english and system.names_english[0] in iau_names_given):
                star = system
            iau_names_given.add(name)

            # Make the IAU name the star's first name
            if star.names_english is None:
                star.names_english = []
            if name in star.names_english:
                star.names_english.remove(name)
            star.add_english_name(new_name=name, prepend=True)
            star_data.add_star(star_descriptor=star)
            names_added += 1

    logging.info("-> Added {:,} IAU names; {:,} could not be matched to a star.".format(names_added, names_unmatched))


def merge_star_catalogues(magnitude_limit: Optional[float] = None, preserve: bool = False) -> None:
    """
    Main entry point for merging all available star catalogues.

    :param magnitude_limit:
        The magnitude of the faintest stars to include in the output catalogue
    :param preserve:
        If true, then we preserve a copy of all the temporary sqlite3 databases from each input catalogue, for
        debugging purposes.
    :return:
        None
    """

    # Make sure output directory exists
    os.system("mkdir -p {}".format(output_path))

    # Big list of information about each star
    db_path: Final[str] = os.path.join(output_path, "all_stars.sqlite3")
    star_data: StarList = StarList(magnitude_limit=magnitude_limit, require_unique_ids=True, db_path=db_path)

    # List of functions that read input catalogues
    reader_functions: Final[List[Dict[str, Any]]] = [
        {
            'name': "manual",
            'reader_function': read_manual_entries,
            'create_new_entries': True
        },
        {
            'name': "ybsc",
            'reader_function': read_from_ybsc,
            'create_new_entries': True
        },
        {
            'name': "hipparcos",
            'reader_function': read_from_hipparcos,
            'create_new_entries': True
        },
        {
            'name': "tycho1",
            'reader_function': read_from_tycho_1,
            'create_new_entries': True
        },
        {
            'name': "tycho2",
            'reader_function': read_from_tycho_2,
            'create_new_entries': True
        },
        {
            'name': "hipparcos_new",
            'reader_function': read_from_hipparcos_new,
            'create_new_entries': True
        },
        {
            'name': "edr3",
            'reader_function': read_from_gaia_edr3,
            'create_new_entries': False
        },
    ]

    # Read each catalogue in turn
    reader_info: dict
    for reader_info in reader_functions:
        reader_function: Callable = reader_info['reader_function']
        reader_name: str = reader_info['name']
        create_new_entries: bool = reader_info['create_new_entries']

        new_entries: StarList
        source: str

        # Read input catalogue
        new_entries, source = reader_function()

        # If debugging is requested, search new data for the targets we are monitoring
        if debugging_active():
            generate_debugging_output(target=star_data, new_entries=new_entries)

        # Merge new catalogue into output
        merge_databases(target=star_data, new_entries=new_entries, source=source, create_new_entries=create_new_entries)

        # Debugging
        list_multiple_star_systems(target=star_data, max_children=1)
        display_multiple_star_statistics(target=star_data)

        if preserve:
            db_preservation_path: str = os.path.join(output_path, "input_{}.sqlite3".format(reader_name))
            new_entries.star_db.commit()
            assert new_entries.star_db.db_path is not None
            shutil.copyfile(new_entries.star_db.db_path, db_preservation_path)

    # Remove spurious Tycho-1 entries, which no other catalogue confirms
    remove_unconfirmed_tycho_1_stars(target=star_data)

    # Give variable-star designations which the Bright Star Catalogue lists against the wrong component to the right star
    assign_misattributed_variables(star_data=star_data)

    # Merge records which the matching by catalogue ID has left describing the same star twice
    logging.info("Merging duplicate members of multiple-star systems...")
    merge_duplicate_components(target=star_data)

    # Arrange the double stars which Hipparcos resolved into systems and their components
    logging.info("Arranging double stars resolved by Hipparcos...")
    arrange_hipparcos_doubles(target=star_data)

    # A component created from the Hipparcos data may duplicate a record which the arrangement missed
    merge_duplicate_components(target=star_data)
    list_multiple_star_systems(target=star_data, max_children=1)
    display_multiple_star_statistics(target=star_data)

    # Update Bayer / Flamsteed star names
    read_bayer_flamsteed_cross_index(star_data=star_data)
    group_designated_systems(star_data=star_data)
    merge_duplicate_components(target=star_data)
    move_designations_to_systems(star_data=star_data)

    # Update English star names
    assign_english_names(star_data=star_data)

    # Create a histogram of the brightness of all the stars we have inserted into catalogue
    bin_size: float = 0.25
    bin_min: float = -2
    bin_max: float = 20

    logging.info("-> Total of {:,} stars with valid magnitudes.".format(
        star_data.star_db.count_stars_with_valid_magnitudes()))

    # Display a brightness histogram as a table
    logging.info("Brightness histogram:")
    total_stars: int = 0
    for bin_pos in np.arange(bin_min, bin_max, bin_size):
        val: int = star_data.star_db.count_stars_in_magnitude_range(mag_min=bin_pos, mag_max=bin_pos + bin_size)
        total_stars += val
        logging.info("* Mag {:6.2f} to {:6.2f} -- {:9,} stars (total {:11,} stars)".format(
            bin_pos, bin_pos + bin_size, val, total_stars))

    # Produce output catalogues
    write_star_charter_catalogue(star_data=star_data)


def write_star_charter_catalogue(star_data: StarList) -> None:
    """
    Write the text-based catalogue of stars which StarCharter reads.

    All positions are propagated to epoch J2000.0 (in the ICRS frame), and each star's proper motion is listed, so
    that StarCharter can compute the star's position at any other epoch.

    Multiple stars are listed both as a record for the whole system and as records for its components, which a chart
    must never draw together. The last three columns say when to draw each record: r_min and r_max (arcsec; r_max is
    zero for no upper limit), and the magnitude of the outermost system of its hierarchy. A chart which can separate
    stars r arcseconds apart draws the record if r_min <= r < r_max. StarCharter works out r from the size of the dot
    it draws for a star of the system's magnitude (see <star_drawn_at_resolution> in <src/astroGraphics/stars.c>).
    For stars which are not part of a multiple-star system, r_min and r_max are both zero.

    :param star_data:
        The merged database of stars.
    :return:
        None
    """
    star_name_converter: StarNameConversion = StarNameConversion()

    logging.info("Producing output data catalogues")

    # Remove the old output. StarCharter regenerates its binary file whenever this text file is newer than it.
    star_charter_output: Final[str] = os.path.join(output_path, "star_charter_stars.dat.gz")
    for old_file in [star_charter_output] + glob.glob(os.path.join(output_path, "*.bin")):
        if os.path.exists(old_file):
            os.unlink(old_file)

    # Limiting magnitude of 14 for StarCharter
    mag_limit: Final[float] = 14
    stars_within_magnitude_limit: Final[int] = star_data.star_db.count_stars_in_magnitude_range(
        mag_min=-50, mag_max=mag_limit)

    # The angular resolutions at which a chart should draw each record of a multiple-star system: either the record
    # for the whole system, or the records for its components, but never both
    resolution_limits: Final[Dict[int, Tuple[float, float, float]]] = star_data.multiple_star_resolution_limits()

    # Write output as a text file for use in StarCharter
    with gzip.open(star_charter_output, "wt") as output_star_charter:
        # Show progress
        progress_total: Final[int] = stars_within_magnitude_limit
        progress_steps: Final[int] = 20
        last_display: str = ""

        # Loop over all the objects we've catalogued
        for counter, star in enumerate(star_data.star_db.search(order_by='mag', mag_faintest=mag_limit)):
            # Progress update
            if counter % 100 == 0:
                progress_str: str = "Writing output... {:3.0f}% done".format(
                    (floor(counter / progress_total * progress_steps) / progress_steps * 100))
                if progress_str != last_display:
                    logging.info(progress_str)
                    last_display = progress_str

            # name_1 is the star's Bayer letter, as a UTF8 character
            # name_2 is 'x-c' where x is name_1 and c is the constellation
            # name_3 is the star's English name, which spaces rendered as underscores
            # name_4 is the star's catalogue name, e.g. "V337_Car"
            # name_5 is 'y' where y is the Flamsteed number
            name_1 = name_2 = name_3 = name_4 = name_5 = "-"

            # Populate variables with data from the StarDescriptor structure
            ra: float = star.ra if star.ra is not None else np.nan
            decl: float = star.decl if star.decl is not None else np.nan

            # Propagate position from the epoch of the source catalogue to the standard output epoch
            pm_ra: float
            pm_dec: float
            pm_ra, pm_dec = proper_motion_components(star=star)
            if isfinite(ra) and isfinite(decl):
                position_epoch: float = position_epoch_by_source.get(star.source_pos, output_epoch)
                ra, decl = propagate_position(ra=ra, decl=decl, pm_ra=pm_ra, pm_dec=pm_dec,
                                              years=output_epoch - position_epoch)
            parallax: float = star.parallax if star.parallax is not None else np.nan
            dist: float = star.dist if star.dist is not None else np.nan
            mag_bv: float = star.color_bv if star.color_bv is not None else np.nan

            # Catalogue numbers for this star
            ybsn_num: int = star.names_bs_num if star.names_bs_num is not None else 0
            hd_num: int = star.names_hd_num if star.names_hd_num is not None else 0
            hip_num: int = star.names_hip_num if star.names_hip_num is not None else 0
            tycho_id: str = star.names_tycho_id if star.names_tycho_id is not None else ""
            edr3_id: str = star.names_edr3_id if star.names_edr3_id is not None else ""

            # Something dodgy has happened if this star doesn't have any catalogue identifications
            if (not ybsn_num) and (not hd_num) and (not hip_num) and (not tycho_id) and (not edr3_id) and \
                    (not star.names_ccdm):
                logging.info("Warning: Star in database with no valid catalogue IDs")
                continue

            # Names for this star
            if star.names_english:
                # StarCharter using whitespace-sep columns
                name_3: str = re.sub(' ', '_', star.names_english[0])

                # JSON output allows spaces in the names of stars
            if star.names_catalogue_ref:
                # StarCharter using whitespace-sep columns
                name_4: str = re.sub(' ', '_', star.names_catalogue_ref[0])

            if star.names_const:
                if star.names_bayer_letter:
                    name_bayer_letter: str = star.names_bayer_letter
                    name_1: str = star_name_converter.greek_html_to_utf8(
                        in_str=star_name_converter.name_to_html(in_str=name_bayer_letter)
                    )
                    name_2: str = "{}-{}".format(name_1, star.names_const)
                if star.names_flamsteed_number:
                    name_5: str = "{}".format(star.names_flamsteed_number)

            # Draw this star on charts whose angular resolution r (arcsec) satisfies r_min <= r < r_max. We write
            # r_max = 0 when there is no upper limit. <mag_system> is the magnitude of the outermost system of the
            # hierarchy this star belongs to, from which StarCharter works out the chart's resolution for it.
            r_min, r_max, mag_system = resolution_limits.get(star.id, (0., float('inf'), star.mag_reference))
            if not isfinite(r_max):
                r_max = 0.

            output_star_charter.write("""
{:6d} {:6d} {:8d} {:17.12f} {:17.12f} {:12.4f} {:12.4f} {:17.12f} {:17.12f} {:17.12f} {:17.12f} {:s} {:s} {:s} {:s} {:s} \
{:.4f} {:.4f} {:.3f}
""".format(hd_num, ybsn_num, hip_num, ra, decl, pm_ra, pm_dec, star.mag_reference, mag_bv, parallax, dist,
           name_1, name_2, name_3, name_4, name_5, r_min, r_max, mag_system).strip()
                                      )
            output_star_charter.write("\n")


# Do it right away if we're run as a script
if __name__ == "__main__":
    # Read command-line arguments
    parser = argparse.ArgumentParser(description=__doc__)

    # Add command-line options
    parser.add_argument('--magnitude-limit', required=False, dest='magnitude_limit', type=float,
                        help='Faintest magnitude of stars to store in catalogue')
    parser.add_argument('--preserve', dest='preserve', action='store_true',
                        help='Keep a copy of all the temporary sqlite3 databases from each input catalogue.')
    parser.add_argument('--no-preserve', dest='preserve', action='store_false',
                        help='Do not keep temporary databases (recommended; default).')
    parser.add_argument('--output-only', dest='output_only', action='store_true',
                        help='Do not re-merge the input catalogues; just regenerate the StarCharter catalogue from '
                             'the existing merged database <all_stars.sqlite3>.')
    parser.set_defaults(preserve=False, output_only=False)
    args = parser.parse_args()

    # Set up logging
    logging.basicConfig(level=logging.INFO,
                        stream=sys.stdout,
                        format='[%(asctime)s] %(levelname)s:%(filename)s:%(message)s',
                        datefmt='%d/%m/%Y %H:%M:%S')
    logging.info(__doc__.strip())

    # Perform merger operation
    if args.output_only:
        write_star_charter_catalogue(star_data=StarList(db_path=os.path.join(output_path, "all_stars.sqlite3"),
                                                        read_only=True))
    else:
        merge_star_catalogues(magnitude_limit=args.magnitude_limit, preserve=args.preserve)
