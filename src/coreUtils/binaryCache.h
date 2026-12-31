// binaryCache.h
//
// -------------------------------------------------
// Copyright 2015-2027 Dominic Ford
//
// This file is part of StarCharter.
//
// StarCharter is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// StarCharter is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with StarCharter.  If not, see <https://www.gnu.org/licenses/>.
// -------------------------------------------------

#ifndef BINARY_CACHE_H
#define BINARY_CACHE_H 1

int binary_cache_lock(const char *binary_filename);

void binary_cache_unlock(int lock_fd);

void binary_cache_tmp_filename(const char *binary_filename, char *tmp_filename, int tmp_filename_length);

int binary_cache_commit(const char *binary_filename);

#endif
