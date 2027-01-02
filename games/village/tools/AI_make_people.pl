# Made by AI
# Two people for the village: a hooded wanderer, and a woman with a flower in her hair. Run it in the folder of the game village.
use strict; use warnings;
use constant PI => 3.14159265358979;
my $base = '../block-worlds/models/player/AI_villager_woman.txt'; # a figure with good proportions to start from
my @order; my %part;
sub start { @order = (); %part = (); open my $h, '<:raw', $base or die $base; local $/; my $t = <$h>; $t =~ s/\r//g;
  while ($t =~ /^\[part ([^\]]+)\]\n((?:[^\[\n].*\n?)*)/mg) { push @order, $1; $part{$1} = $2; } }
sub put { my ($name, $text) = @_; push @order, $name unless $part{$name}; $part{$name} = $text; }
sub drop { for my $name (@_) { delete $part{$name}; @order = grep { $_ ne $name } @order; } }
sub color { my ($c, @names) = @_; for (@names) { $part{$_} =~ s/^color = .*/color = $c/m or die $_; } }
sub box { my ($name, $at, $size, $color, $to) = @_; put($name, "position = $at\nsize = $size\ncolor = $color\n" . ($to ? "attached to = $to\n" : '')); }
# A shape of points in meters and faces that go around each other.
sub mesh { my ($name, $points, $faces, $color, $to, $more) = @_;
  my (@low, @high); for my $p (@$points) { for (0..2) { $low[$_] = $p->[$_] if !defined $low[$_] || $p->[$_] < $low[$_]; $high[$_] = $p->[$_] if !defined $high[$_] || $p->[$_] > $high[$_]; } }
  my @mid = map { ($low[$_] + $high[$_]) / 2 } 0..2; my @size = map { $high[$_] - $low[$_] } 0..2;
  my $f = sub { my $s = sprintf('%.4f', $_[0]); $s =~ s/0+$//; $s =~ s/\.$//; $s eq '-0' ? 0 : $s };
  put($name, 'position = ' . join(', ', map { $f->($_) } @mid) . "\nsize = " . join(', ', map { $f->($_) } @size) . "\ncolor = $color\n" . ($to ? "attached to = $to\n" : '')
    . 'points = ' . join('; ', map { my $p = $_; join ', ', map { $f->(($p->[$_] - $mid[$_]) / $size[$_]) } 0..2 } @$points) . "\nfaces = " . join('; ', map { join ', ', @$_ } @$faces) . "\nsmooth = yes\n" . ($more // '')); }
# Rings on top of each other: [height, half the width, front, back, how square, middle in depth].
sub rings { my ($name, $levels, $color, $to, $fold) = @_; my $n = 24; my (@p, @f);
  for my $l (@$levels) { my ($y, $w, $front, $back, $square, $z) = @$l; $square ||= 2.6;
    for my $i (0..$n-1) { my $a = 2 * PI * $i / $n; my ($c, $s) = (cos $a, sin $a); my $wave = $fold ? 1 + $fold * ($levels->[-1][0] - $y) * cos(6 * $a) : 1;
      my $q = sub { my $v = shift; ($v < 0 ? -1 : 1) * abs($v) ** (2 / $square) };
      push @p, [$w * $q->($c) * $wave, $y, ($z // 0) + ($s > 0 ? $back : $front) * $q->($s) * $wave]; } }
  for my $l (0..$#$levels-1) { for my $i (0..$n-1) { my $j = ($i + 1) % $n; push @f, [($l+1)*$n+$i, ($l+1)*$n+$j, $l*$n+$j, $l*$n+$i]; } }
  push @f, [0..$n-1], [reverse map { $#$levels * $n + $_ } 0..$n-1]; mesh($name, \@p, \@f, $color, $to); }
# A bent sheet with some thickness: $at->(u, v, side) gives a place, with side 0 outside and 1 inside.
sub sheet { my ($name, $nu, $nv, $at, $color, $to, $flip) = @_; my (@p, @f); my $id = sub { my ($u, $v, $s) = @_; ($s * ($nv + 1) + $v) * ($nu + 1) + $u };
  for my $s (0, 1) { for my $v (0..$nv) { for my $u (0..$nu) { push @p, $at->($u / $nu, $v / $nv, $s); } } }
  for my $v (0..$nv-1) { for my $u (0..$nu-1) { push @f, [$id->($u,$v,0), $id->($u+1,$v,0), $id->($u+1,$v+1,0), $id->($u,$v+1,0)], [$id->($u,$v+1,1), $id->($u+1,$v+1,1), $id->($u+1,$v,1), $id->($u,$v,1)]; } }
  for my $u (0..$nu-1) { push @f, [$id->($u+1,0,0), $id->($u,0,0), $id->($u,0,1), $id->($u+1,0,1)], [$id->($u,$nv,0), $id->($u+1,$nv,0), $id->($u+1,$nv,1), $id->($u,$nv,1)]; }
  for my $v (0..$nv-1) { push @f, [$id->(0,$v,0), $id->(0,$v+1,0), $id->(0,$v+1,1), $id->(0,$v,1)], [$id->($nu,$v+1,0), $id->($nu,$v,0), $id->($nu,$v,1), $id->($nu,$v+1,1)]; }
  @f = map { [reverse @$_] } @f if $flip; mesh($name, \@p, \@f, $color, $to); }
sub save { my ($file, $about) = @_; open my $h, '>:raw', $file or die $file; print $h "# Made by AI\n# $about\n# Made by tools/AI_make_people.pl. Edit it with the model editor, or by hand.\n\nbase = AI_Block_Base_Model_10\n"; for (@order) { my $b = $part{$_}; $b =~ s/\n*$/\n/; print $h "\n[part $_]\n$b"; } }

# ---- The hooded wanderer ----
start();
my ($cloth, $dark, $wool, $leather, $gold) = ('#5B3F70', '#4A3660', '#342A40', '#5A3D27', '#C9A24A');
drop('hair top', 'hair back', 'hair left', 'hair right', 'long hair', 'fringe side', 'fringe side 2');
color($cloth, 'torso', 'left upper arm', 'right upper arm'); color('#2B2636', 'left upper leg', 'right upper leg', 'left lower leg', 'right lower leg'); color($leather, 'belt'); color($gold, 'buckle');
color($gold, 'left cuff', 'right cuff');
box('hair', '0, 1.86, -0.02', '0.42, 0.1, 0.4', '#5E3A24', 'head');
# A hood is an arch over the head that gets smaller to the back, with a rim in front.
sheet('hood', 16, 8, sub { my ($u, $v, $s) = @_;
  my $a = PI * (1.16 - 1.32 * $u); my $thick = $s ? 0.028 : 0; my $back = $v ** 1.6;
  my $w = (0.272 - 0.03 * $back) - $thick; my $h = (0.262 - 0.015 * $back) - $thick;
  my ($c, $n) = (cos $a, sin $a); my $q = sub { my $x = shift; ($x < 0 ? -1 : 1) * abs($x) ** (2 / 4.2) };
  my $peak = $n > 0 ? 0.03 * (1 - abs $c) ** 2 : 0; my $low = $n < 0 ? 1.15 : 1;
  my $z = -0.262 + (0.262 + 0.285 - $thick) * (1 - (1 - $v) ** 1.25) - ($n > 0 ? 0.035 * $n * (1 - $v) : 0);
  [$w * $q->($c), 1.735 + $h * $q->($n) * $low + $peak - 0.03 * $back, $z] }, $dark, 'head', 1);
rings('hood back', [[1.44, 0.17, 0.1, 0.06, 2.6, 0.17], [1.49, 0.2, 0.08, 0.08, 2.6, 0.19], [1.56, 0.225, 0.06, 0.1, 3, 0.2], [1.7, 0.235, 0.06, 0.115, 2.7, 0.2], [1.83, 0.225, 0.06, 0.1, 2.6, 0.2], [1.95, 0.17, 0.05, 0.06, 2.4, 0.2]], $dark, 'head');
rings('mantle', [[1.2, 0.405, 0.255, 0.265, 2.5], [1.23, 0.408, 0.257, 0.268, 2.5], [1.36, 0.408, 0.245, 0.255, 2.8], [1.47, 0.402, 0.21, 0.225, 2.8], [1.515, 0.37, 0.175, 0.195, 2.6], [1.55, 0.22, 0.15, 0.17, 2.4]], $dark, 'torso');
rings('mantle hem', [[1.185, 0.408, 0.258, 0.268, 2.5], [1.212, 0.414, 0.262, 0.273, 2.5]], $gold, 'torso');
box('clasp', '0, 1.47, -0.205', '0.07, 0.07, 0.03', $gold, 'torso');
# The cloak hangs in folds from the shoulders, open in front.
sheet('cloak', 28, 8, sub { my ($u, $v, $s) = @_; my $a = PI * (-0.08 + 1.16 * $u); my $thick = $s ? 0.02 : 0;
  my $fold = 0.022 * $v * cos(2 * PI * 5 * $u); my $w = 0.30 + 0.12 * $v + $fold - $thick; my $d = 0.215 + 0.13 * $v + $fold - $thick;
  [-$w * cos $a, 1.38 - 1.1 * $v + 0.03 * $v * cos(2 * PI * 5 * $u), 0.0 + $d * sin $a] }, $cloth, 'torso', 1);
color($dark, 'torso');
for (['left', -1], ['right', 1]) { my ($side, $k) = @$_; my $x = 0.305 * $k;
  # Sleeves that get wider to the hand
  my @sleeve = ([0.86, 0.1, 0.105, 0.115, 3], [0.88, 0.102, 0.107, 0.117, 3], [1.02, 0.09, 0.09, 0.095, 3.2], [1.17, 0.078, 0.083, 0.083, 3.4]);
  rings("$side sleeve", \@sleeve, $cloth, "$side lower arm"); $part{"$side sleeve"} =~ s/^position = [-\d.]+/position = $x/m;
  box("$side sleeve hem", "$x, 0.868, 0.003", '0.214, 0.026, 0.236', $gold, "$side lower arm");
  color($dark, "$side upper arm"); }
box('pouch', '0.17, 1.06, -0.165', '0.1, 0.11, 0.06', '#6B4A2E', 'torso'); box('pouch flap', '0.17, 1.095, -0.172', '0.108, 0.045, 0.064', $leather, 'torso');
save('models/player/AI_hooded_wanderer_2.txt', 'A wanderer with a hood, a mantle and a cloak that hangs in folds.');

# ---- The woman with a flower ----
start();
my ($shirt, $denim, $deep) = ('#39394A', '#3E6FA8', '#335C8C');
# Clothes are the body once more, a little larger, so they follow its shape.
my ($points, $center, $size) = map { my $k = $_; $part{torso} =~ /^$k = (.*)/m; $1 } qw(points position size);
my @c = split /, /, $center; my @s = split /, /, $size; my @body = map { my @p = split /, /; [map { $c[$_] + $p[$_] * $s[$_] } 0..2] } split /; /, $points;
sub wear { my ($name, $from, $to, $by, $color, $low) = @_; my (@p, @f); my $n = 16; my $levels = $to - $from;
  for my $l ($from..$to) { for my $i (0..$n-1) { my $p = $body[$l * $n + $i]; my $long = sqrt($p->[0] ** 2 + $p->[2] ** 2); my $k = 1 + $by / $long; push @p, [$p->[0] * $k, $p->[1] + ($l == $from ? $low : 0), $p->[2] * $k]; } }
  for my $l (0..$levels-1) { for my $i (0..$n-1) { my $j = ($i + 1) % $n; push @f, [($l+1)*$n+$i, ($l+1)*$n+$j, $l*$n+$j, $l*$n+$i]; } }
  push @f, [0..$n-1], [reverse map { $levels * $n + $_ } 0..$n-1]; mesh($name, \@p, \@f, $color, 'torso'); }
color('#E0AE88', 'torso');
wear('shirt', 4, 9, 0.014, $shirt, 0.01); wear('jeans', 0, 3, 0.012, $denim, 0);
color($shirt, 'left upper arm', 'right upper arm'); color($denim, 'left upper leg', 'right upper leg', 'left lower leg', 'right lower leg');
box('belt', '0, 1.05, -0.007', '0.476, 0.05, 0.352', '#2F241C', 'torso'); box('buckle', '0, 1.05, -0.185', '0.075, 0.06, 0.02', '#E2C15A', 'torso');
rings('belt', [[1.025, 0.247, 0.186, 0.175, 2.7], [1.075, 0.236, 0.182, 0.17, 2.7]], '#2F241C', 'torso'); box('buckle', '0, 1.05, -0.19', '0.075, 0.056, 0.02', '#E2C15A', 'torso');
for (['left', -0.132], ['right', 0.132]) { my ($side, $x) = @$_; box("$side trouser cuff", "$x, 0.215, 0.001", '0.206, 0.05, 0.206', '#6E96C4', "$side lower leg"); }
# Five petals on one round shape, on the side of her hair
{ my (@p, @f); my $n = 40; my ($x, $y, $z) = (-0.205, 1.86, -0.2);
  for my $s (0, 1) { for my $i (0..$n-1) { my $a = 2 * PI * $i / $n; my $r = 0.038 + 0.04 * abs(cos(2.5 * $a)); push @p, [$x + $r * cos $a, $y + $r * sin $a, $z - 0.025 + $s * 0.03]; } }
  push @p, [$x, $y, $z - 0.032], [$x, $y, $z + 0.005];
  for my $i (0..$n-1) { my $j = ($i + 1) % $n; push @f, [$j, $i, 2 * $n], [$n + $i, $n + $j, 2 * $n + 1], [$i, $j, $n + $j, $n + $i]; }
  mesh('flower', \@p, \@f, '#E24B8A', 'head'); box('flower middle', join(', ', $x, $y, $z - 0.034), '0.036, 0.036, 0.02', '#F2D24A', 'head'); }
save('models/player/AI_block_woman_2.txt', 'A woman in a short shirt and jeans, with a flower in her hair.');
