// asciiDouble.c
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

#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>
#include <string.h>
#include <ctype.h>

//! get_digit - Turn a numeric character into an int
//! \param [in] c The character to convert
//! \return The integer represented by the character

int get_digit(const char c) {
    if ((c >= '0') && (c <= '9')) return (c - '0');
    return 0;
}

//! get_float - Extract a floating point number from a string
//! \param [in] str The input string
//! \param [out] n_chars Return the number of characters occupied by the float returned (optional)
//! \return The floating point value extracted

double get_float(const char *str, int *n_chars) {
    double accumulator = 0;
    int decimals = 0;
    unsigned char past_decimal_point = 0;
    unsigned char negative = 0;
    int pos = 0;
    int pos2 = 0;

    if (str[pos] == '-') {
        negative = 1;
        pos++;
    }  /* Deal with negatives */
    else if (str[pos] == '+') { pos++; }  /* Deal with e.g. 1E+09 */

    while (((str[pos] >= '0') && (str[pos] <= '9')) || (str[pos] == '.')) {
        if (str[pos] == '.') {
            past_decimal_point = 1;
        } else {
            accumulator = ((10 * accumulator) + (((int) str[pos]) - 48));
            if (past_decimal_point == 1) decimals++;
        }
        pos++;
    }

    while (decimals != 0)                                         /* Deals with decimals */
    {
        decimals--;
        accumulator /= 10;
    }

    if (negative == 1) accumulator *= -1;                         /* Deals with negatives */

    if ((str[pos] == 'e') || (str[pos] == 'E') || (str[pos] == 'd') || (str[pos] == 'D'))
        accumulator *= pow(10.0, get_float(str + pos + 1, &pos2)); /* Deals with exponents */

    if (pos2 > 0) pos += (1 + pos2); // Add on characters taken up by exponent, including one for the 'e' character.
    if (pos == 0) pos = -1; // Alert the user that this was a blank string!
    if (n_chars != NULL) *n_chars = pos;
    return accumulator;
}

//! valid_float - See whether candidate string is a valid float
//! \param [in] str The input string
//! \param [out] end The number of characters occupied by the floating point value (optional)
//! \return Boolean flag indicating whether a valid floating-point value was found.

int valid_float(const char *str, int *end) {
    unsigned char past_decimal_point = 0, had_number = 0, expvalid = 1;
    int pos = 0;
    int pos2 = 0;

    if (str[pos] == '-') { pos++; }  /* Deal with negatives */
    else if (str[pos] == '+') { pos++; }  /* Deal with e.g. 1E+09 */

    while (((str[pos] >= '0') && (str[pos] <= '9')) || (str[pos] == '.')) {
        if (str[pos] == '.') {
            if (past_decimal_point) goto VALID_FLOAT_ENDED;
            else past_decimal_point = 1;
        } else { had_number = 1; }
        pos++;
    }

    if (!had_number) return 0;

    if ((str[pos] == 'e') || (str[pos] == 'E')) /* Deals with exponents */
    {
        expvalid = valid_float(str + pos + 1, &pos2);
        pos += pos2 + 1;
    }

    while ((str[pos] != '\0') && (str[pos] <= ' ')) pos++; /* Fast-forward over spaces at end */

    VALID_FLOAT_ENDED:
    if ((!had_number) || (!expvalid)) return 0;
    if (end == NULL) return 1;
    if ((*end >= 0) && (pos < *end)) return 0;
    *end = pos;
    return 1;
}

//! numeric_display - Render a string-representation of a double in either %f or %e formats
//! \param [in] in The floating point value to render
//! \param [in] N Choose one of four internal static char buffers to hold the result (N=0...3)
//! \param [in] sig_fig The number of significant figures to display
//! \param [in] latex Boolean flag indicating whether we should produce LaTeX output (true) or human-readable output
//! (false)
//! \return String-representation, contained in a static char buffer which may be overwritten by subsequent calls

char *numeric_display(const double in, const int N, const int sig_fig, const int latex) {
    static char format[16], output_a[128], output_b[128], output_c[128], output_d[128];
    double x, AccLevel;
    char *output;
    int decimal_level, dp_max, i, j, k, l;
    if (N == 0) output = output_a;
    else if (N == 1) output = output_b;
    else if (N == 2) output = output_c;
    else output = output_d;
    if ((fabs(in) < 1e10) && (fabs(in) > 1e-3)) {
        x = fabs(in);
        AccLevel = x * (1.0 + pow(10, -sig_fig));
        dp_max = (int) (sig_fig - log10(x));
        for (decimal_level = 0; decimal_level < dp_max; decimal_level++)
            if ((x - ((floor(x * pow(10, decimal_level)) / pow(10, decimal_level)) - x)) < AccLevel)break;
        snprintf(format, 16, "%%.%df", decimal_level);
        snprintf(output, 128, format, in);
    } else {
        if (in == 0) { strcpy(output, "0"); }
        else {
            x = fabs(in);
            x /= pow(10, (int) log10(x));
            AccLevel = x * (1.0 + pow(10, -sig_fig));
            for (decimal_level = 0; decimal_level < sig_fig; decimal_level++)
                if ((x - ((floor(x * pow(10, decimal_level)) / pow(10, decimal_level)) - x)) < AccLevel)break;
            snprintf(format, 16, "%%.%de", decimal_level);
            snprintf(output, 128, format, in);
            if (latex) // Turn 1e10 into nice latex
            {
                for (i = 0; ((output[i] != '\0') && (output[i] != 'e') && (output[i] != 'E')); i++);
                if (output[i] != '\0') {
                    for (j = i, k = i + 32; output[j] != '\0'; j++) output[j + 32] = output[j];
                    output[j + 32] = '\0';
                    strcpy(output + i, "\\times10^{");
                    i += strlen(output + i); // Replace e with times ten to the...
                    k++; // FFW over the E
                    if (output[k] == '+') k++; // We don't need to say +8... 8 will do
                    for (l = 0, j = k; output[j] != '\0'; j++) {
                        if ((output[j] > '0') && (output[j] <= '9')) l = 1;
                        if ((l == 1) || (output[j] != '0')) output[i++] = output[j];
                    } // Turn -08 into -8
                    output[i++] = '}';
                    output[i++] = '\0';
                }
            }
        }
    }
    for (i = 0; ((output[i] != '\0') && (output[i] != '.')); i++); // If we have trailing decimal zeros, get rid of them
    if (output[i] != '.') return output;
    for (j = i + 1; isdigit(output[j]); j++);
    if (i == j) return output;
    for (k = j - 1; output[k] == '0'; k--);
    if (k == i) k--;
    k++;
    if (k == j) return output;
    strcpy(output + k, output + j);
    return output;
}

//! double_equal - Test whether two floating-point values are approximately equal, to within one part in 10^7
//! \param [in] a First value
//! \param [in] b Second value
//! \return Boolean flag indicating equality

unsigned char double_equal(const double a, const double b) {
    if ((fabs(a) < 1e-100) && (fabs(b) < 1e-100)) return 1;
    if ((fabs(a - b) < fabs(1e-7 * a)) && (fabs(a - b) < fabs(1e-7 * b))) return 1;
    return 0;
}

//! file_readline - Read a line from a file into a character buffer, up until the next newline character. A maximum
//! of <max_length> characters are read. The output character buffer is always null-terminated. The file handle is
//! fast-forwarded to the next new-line, or by <max_length> characters, whichever happens sooner.
//! \param [in] file The file handle to read from
//! \param [out] output The character buffer into which to write the characters read
//! \param [in] max_length The maximum number of characters to write to output, including null termination

void file_readline(FILE *file, char *output, const int max_length) {
    char c = '\x07';
    char *output_scan = output;
    int i = 0;

    while (((int) c != '\n') && (!feof(file)) && (!ferror(file)))
        if ((fscanf(file, "%c", &c) >= 0) && (c != '\n') && (c != '\r') && (i < max_length - 2)) {
            // Replace any other control characters (e.g. tabs or NUL bytes) with spaces, rather than dropping them,
            // so that fixed-width columns later in the line keep their positions
            if ((((int) c) >= 0) && (((int) c) < 32)) c = ' ';
            i++;
            *(output_scan++) = c;
        }
    *output_scan = '\0';
}

//! get_word - Returns the first word from <in>, terminated by any whitespace. Returns a maximum of <max> characters.
//! \param [out] out The character buffer into which to write the extracted word. Always null terminated.
//! \param [in] in The input character stream
//! \param [in] max The maximum number of characters to write to out, including null termination.

void get_word(char *out, const char *in, const int max) {
    int count = 0;
    while ((*in <= ' ') && (*in > '\0')) in++; /* Fast-forward over preceding whitespace */
    while (((*in > ' ') || (*in < '\0')) && (count < (max - 1))) {
        *(out++) = *(in++);
        count++;
    }
    *out = '\0'; /* Terminate output */
}

//! next_word - Fast forward a character pointer over one word, and return pointer to next word.
//! \param [in] in The pointer to the character array we are to advance by one word
//! \return The pointer to the first non-whitespace character of the second word in the input string

const char *next_word(const char *in) {
    while ((*in <= ' ') && (*in > '\0')) in++; /* Fast-forward over preceding whitespace */
    while ((*in > ' ') || (*in < '\0')) in++; /* Fast-forward over one word */
    while ((*in <= ' ') && (*in > '\0')) in++; /* Fast-forward over whitespace before next word */
    return in; /* Return pointer to next word */
}

//! friendly_time_string - Return pointer to time string in standard format, stored in a static string buffer which will
//! by overwritten by subsequent function calls.
//! \return A time string

char *friendly_time_string() {
    time_t timenow;
    timenow = time(NULL);
    return (ctime(&timenow));
}

//! str_strip - Strip whitespace from both ends of a string and copy to a new character array
//! \param [in] in The input string to strip
//! \param [out] out Character buffer into which to write the stripped string
//! \return Pointer to <out>

char *str_strip(const char *in, char *out) {
    char *scan = out;
    while ((*in <= ' ') && (*in > '\0')) in++;
    while ((*in != '\0')) *(scan++) = *(in++);
    scan--;
    while ((scan > out) && (*scan <= ' ') && (*scan >= '\0')) scan--;
    *++scan = '\0';
    return out;
}

//! str_upper - Copy to capitalised version of a string into a new character buffer
//! \param [in] in The input string to be capitalised
//! \param [out] out The character buffer into which to write the capitalised version
//! \return Pointer to <out>

char *str_upper(const char *in, char *out) {
    char *scan = out;
    while (*in > 0)
        if ((*in >= 'a') && (*in <= 'z')) *scan++ = *in++ + 'A' - 'a';
        else *scan++ = *in++;
    *scan = '\0';
    return out;
}

//! str_lower - Copy to lower-case version of a string into a new character buffer
//! \param [in] in The input string to be converted to lower-case
//! \param [out] out The character buffer into which to write the lower-case version
//! \return Pointer to <out>

char *str_lower(const char *in, char *out) {
    char *scan = out;
    while (*in > 0)
        if ((*in >= 'A') && (*in <= 'Z')) *scan++ = *in++ + 'a' - 'A';
        else *scan++ = *in++;
    *scan = '\0';
    return out;
}

//! str_underline - Write a string of -s which is long enough to underline a string
//! \param [in] in The input string to be underlined
//! \param [out] out The character buffer into which to write the -s to underline <in>
//! \return Pointer to <out>

char *str_underline(const char *in, char *out) {
    char *scan = out;
    while (*in > 0) if (*in++ >= ' ') *scan++ = '-';
    *scan = '\0';
    return out;
}

//! str_slice - Take a slice out of a string and copy it into a new character buffer
//! \param [in] in The input string to take a slice from
//! \param [out] out A character buffer into which to write the slice
//! \param [in] start The first character to copy into a slice
//! \param [in] end The character after the last one to copy into the slice
//! \return Pointer to <out>

char *str_slice(const char *in, char *out, const int start, const int end) {
    char *scan = out;
    int pos = 0;
    while ((pos < start) && (in[pos] != '\0')) pos++;
    while ((pos < end) && (in[pos] != '\0')) *(scan++) = in[pos++];
    *scan = '\0';
    return out;
}

//! str_comma_separated_list_scan - Extract the next item from a comma-separated list, and copy it to <out>
//! \param [in|out] in_scan A pointer to the input string. This is advanced to point to the character after the next
//! comma.
//! \param [out] out Character buffer into which to copy a stripped version of the next comma-separated value
//! \param [in] out_size The size of the buffer <out>
//! \return Pointer to <out>, or NULL if the value was truncated to fit within <out_size>

char *str_comma_separated_list_scan(const char **in_scan, char *out, const size_t out_size) {
    char *outscan = out;
    int truncated = 0;
    while ((**in_scan != '\0') && (**in_scan != ',')) {
        if (outscan - out < (long) out_size - 1) *(outscan++) = **in_scan;
        else truncated = 1;
        (*in_scan)++;
    }
    if (**in_scan == ',') (*in_scan)++; // Fast-forward over comma character
    *outscan = '\0';
    str_strip(out, out);
    return truncated ? NULL : out;
}

//! str_cmp_no_case - A case-insensitive version of the standard strcmp() function
//! \param [in] a First string
//! \param [in] b Second string
//! \return Comparison between strings

int str_cmp_no_case(const char *a, const char *b) {
    char aU, bU;
    while (1) {
        if ((*a == '\0') && (*b == '\0')) return 0;
        if (*a == *b) {
            a++;
            b++;
            continue;
        }
        if ((*a >= 'a') && (*a <= 'z')) aU = *a - 'a' + 'A'; else aU = *a;
        if ((*b >= 'a') && (*b <= 'z')) bU = *b - 'a' + 'A'; else bU = *b;
        if (aU == bU) {
            a++;
            b++;
            continue;
        }
        if (aU < bU) return -1;
        return 1;
    }
}

//! readConfig_fetchKey - Read a line of a configuration file, in the format <key=value>. Extract the key and copy it
//! into the character buffer <out>.
//! \param [in] line The input line of the configuration file
//! \param [out] out The character buffer into which to write the key

void readConfig_fetchKey(const char *line, char *out) {
    char *scan = out;
    while ((*line != '\0') && ((*(scan) = *(line++)) != '=')) scan++;
    *scan = '\0';
    str_strip(out, out);
}

//! readConfig_fetchValue - Read a line of a configuration file, in the format <key=value>. Extract the value and copy
//! it into the character buffer <out>.
//! \param [in] line The input line of the configuration file
//! \param [out] out The character buffer into which to write the value

void readConfig_fetchValue(const char *line, char *out) {
    char *scan = out;
    while ((*line != '\0') && (*line != '=')) line++;
    if (*line == '=') line++;
    while ((*line != '\0') && (*line != '#')) *(scan++) = *(line++);
    *scan = '\0';
    str_strip(out, out);
}

//! split_file_path - Split a file path into a directory path, and the filename. Similar to Python's <os.path.split>.
//! \param [out] out_path - Newly malloced string containing a file path.
//! \param [out] out_file - Newly malloced string containing the filename.
//! \param [in] in_path - Input string containing the full input file path to split.

void split_file_path(char **out_path, char **out_file, const char *in_path) {
    // Find last delimiter
    const char *scan;
    for (scan = in_path + strlen(in_path); scan >= in_path; scan--) {
        if (*scan == '/' || *scan == '\\')
            break;
    }

    if (scan >= in_path) {
        // There is a delimiter: construct separate path and filename fragments
        // printf("--> %ld\n", (long) (scan - in_path));
        *out_path = malloc(scan - in_path + 1);
        strncpy(*out_path, in_path, scan - in_path);
        (*out_path)[scan - in_path] = '\0';
        *out_file = malloc(strlen(scan));
        strcpy(*out_file, scan + 1);
    } else {
        // There is no delimiter: the entire string must be a filename
        *out_path = NULL;
        *out_file = malloc(strlen(in_path) + 1);
        strcpy(*out_file, in_path);
    }
}
