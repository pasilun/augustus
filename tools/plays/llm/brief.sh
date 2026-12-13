#!/bin/bash
# brief.sh <pending file>: the brief, shortened (long fix lines and legends dropped)
f=$1
sed -n '1,/^== ratings/p' $f | grep -v '^== ratings'
grep -E '^- (Culture|Prosperity|Peace|Favour|Population)' $f | cut -c1-60 | tr '\n' ';'; echo
echo "== finance"; sed -n '/== advisor finance/,/== advisor trade/p' $f | sed -n '2,3p'
echo "== trade (warehouses; made, used; setting)"; grep -E '^- [A-Z][a-z]+: ' $f | grep -E 'made [1-9]|in warehouses|route' | grep -vE ': 0 in warehouses(, 0 in granaries)?; made 0, used 0; no trade$'
grep 'employed' $f
echo "== housing groups"; sed -n '/== housing/,/== risks/p' $f | grep '^- '
grep -E '^(Fire|Damage)' $f | cut -c1-60
echo "== gods"; grep -E 'mood [0-9]+/100, coverage' $f | sed 's/wrath bolts/wrath/' | cut -c1-80
sed -n '/== advisor imperial/,/== advisor population/p' $f | grep -v '^== advisor population' | sed -n '2,5p'
sed -n '/== advisor population/,/== last year/p' $f | sed -n '2,4p'
sed -n '/== trade by good/,$p' $f
