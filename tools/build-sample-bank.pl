#!/usr/bin/env perl
use strict;
use warnings;
use File::Basename qw(basename);
use File::Temp qw(tempfile);

my ($input_dir, $output) = @ARGV;
die "usage: $0 samples-dir output.bin\n" unless $input_dir && $output;

my $capacity = $ENV{NDS_SAMPLE_BANK_CAPACITY} // (16 * 1024 * 1024);
die "NDS_SAMPLE_BANK_CAPACITY must be a positive integer\n"
    unless $capacity =~ /^\d+$/ && $capacity > 0;
my $sample_rate = 16384;
my $normalization_dbfs = -0.3;
my $entry_size = 64;
my $max_entries = 64;
my $entries_offset = 64;
my $data_offset = $entries_offset + $entry_size * $max_entries;
die "Sample bank capacity must be at least $data_offset bytes\n"
    if $capacity < $data_offset;
my @files = sort glob("$input_dir/*.wav $input_dir/*.WAV");
die "No WAV files found in $input_dir\n" unless @files;
die "Sample bank supports at most $max_entries files\n" if @files > $max_entries;

sub crc32 {
    my ($data) = @_;
    my $crc = 0xFFFFFFFF;
    for my $byte (unpack('C*', $data)) {
        $crc ^= $byte;
        for (1 .. 8) {
            $crc = ($crc >> 1) ^ (($crc & 1) ? 0xEDB88320 : 0);
        }
    }
    return ($crc ^ 0xFFFFFFFF) & 0xFFFFFFFF;
}

my @samples;
for my $path (@files) {
    print "  SAMPLE  $path\n";
    my ($temporary, $temporary_path) = tempfile();
    close $temporary;
    # Downmix all source channels equally, then resample before peak
    # normalization so the final PCM stored in the ROM reaches -0.3 dBFS.
    system('sox', $path, '-t', 'raw', '--channels', '1',
           '--rate', $sample_rate, '--bits', '16',
           '--encoding', 'signed-integer', '--endian', 'little',
           $temporary_path,
           'remix', '-', 'rate', '-v', $sample_rate,
           'norm', $normalization_dbfs) == 0
        or die "sox failed for $path\n";

    open my $raw, '<:raw', $temporary_path or die "open $temporary_path: $!\n";
    local $/;
    my $data = <$raw>;
    close $raw;
    unlink $temporary_path;

    die "Converted PCM has an invalid byte length for $path\n"
        if length($data) % 2;
    my $peak = 0;
    for my $value (unpack('s<*', $data)) {
        my $magnitude = abs($value);
        $peak = $magnitude if $magnitude > $peak;
    }
    my $peak_dbfs = $peak > 0
        ? 20 * log($peak / 32768) / log(10)
        : undef;
    if (defined $peak_dbfs) {
        die sprintf("Normalization failed for %s (peak %.2f dBFS)\n",
                    $path, $peak_dbfs)
            if abs($peak_dbfs - $normalization_dbfs) > 0.02;
        printf "  READY   mono PCM16, %d Hz, peak %.2f dBFS\n",
               $sample_rate, $peak_dbfs;
    } else {
        print "  READY   mono PCM16, $sample_rate Hz, silent\n";
    }

    my $name = basename($path);
    $name =~ s/\.[^.]+$//;
    $name = substr($name, 0, 31);
    push @samples, { name => $name, data => $data, crc => crc32($data) };
}

my $cursor = $data_offset;
for my $sample (@samples) {
    $cursor = ($cursor + 31) & ~31;
    $sample->{offset} = $cursor;
    $sample->{length} = length($sample->{data});
    $cursor += $sample->{length};
}
die sprintf("Sample bank needs %d bytes but capacity is %d\n", $cursor, $capacity)
    if $cursor > $capacity;

open my $bank, '>:raw', $output or die "open $output: $!\n";
my $header = pack('a8 V8', 'NDSGRN01', 1, $capacity, scalar(@samples),
                  $cursor, $sample_rate, $entry_size, $max_entries, $data_offset);
print {$bank} $header, "\0" x ($entries_offset - length($header));

for my $sample (@samples) {
    print {$bank} pack('a32 V8', $sample->{name}, $sample->{offset},
                       $sample->{length}, $sample->{crc}, 0, 0, 0, 0, 0);
}
print {$bank} "\0" x (($max_entries - @samples) * $entry_size);

for my $sample (@samples) {
    my $position = tell($bank);
    print {$bank} "\0" x ($sample->{offset} - $position);
    print {$bank} $sample->{data};
}
seek($bank, $capacity - 1, 0) or die "seek $output: $!\n";
print {$bank} "\0";
close $bank;

printf "  BANK    %d samples, %.1f KB used of %.1f KB\n",
       scalar(@samples), $cursor / 1024, $capacity / 1024;
