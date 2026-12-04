# SPDX-License-Identifier: GPL-3.0-or-later
"""Prints 'text<TAB>minutes' (or 'None') for many inputs using parse_minutes of earbear.py. Usage: parse_cases.py <folder of earbear.py>"""
import sys
sys.path.insert(0, sys.argv[1])
import earbear as E
cases = ['1:30', '1:30:00', '0:45', '1:5', '1:30:29', '1:30:30', '90', '90m', '90 min', '2h', '2 h', '1h30', '1h 30m', '1h30m', '1.5h', '0.5h', '2,5h',
         '', '  ', 'abc', '1:', ':30', '1:300', '1:30:', '1:30:1:2', 'h', 'm', '1h 30x', '45 minutes', '1 h 5', '12:00:59', ' 5 ', '5M', '1H30', '720', '0',
         '10h', '1.25', '1..5', '-5', '1:30:300', '3h45m', '3h 45']
for c in cases:
    print('%s\t%s' % (c.replace('\t', ' '), E.parse_minutes(c)))
