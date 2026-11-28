/* The game profile: the staged factory GPC read with its sounds, every [SOUND] limit and refusal, the patches a profile
   plays and their limit, the 4,096-byte limit, the screen order, a profile with no [SOUND], the byte-for-byte round
   trip, the Title rewrite, and prof_write saving only what changed. The tree is built on the DOSBox-X C: at run time. */
#include <stdio.h>
#include <string.h>

#include "testlib.h"
#include "../../src/studio/dos.h"
#include "../../src/studio/patch.h"
#include "../../src/studio/profile.h"

#define GPC_DIR "FACTORY\\PROFILES\\GPC"
#define HEAD "[PROFILE]\r\nFORMAT=1\r\nDEFAULT=ENGINE\r\n"
#define SOUND_ENGINE "[SOUND]\r\nPATCH=ENGINE\r\n"

static Profile pr;
static Profile other;
static char err[80];
static char line[100];   /* a key line for engine_sound */
static char buf[PROF_FILE_MAX + 64];   /* the text a case builds */
static char got[PROF_FILE_MAX + 64];   /* what prof_format wrote, or a file read back */
static char orig[PROF_FILE_MAX + 1];
static char fill[64];
static char file_a[2100];
static char file_b[2100];
static Patch patch;
static Patch voice_a;
static Patch voice_b;

static const char *const gpc_files[] = {"GPC.RBG", "ENGINE.RBP", "FALLBK.RBP", "INTRO.RBP", "LIGHTS.RBP", "MENU.RBP", "SQUEAL.RBP"};

/* n copies of c, as a string. */
static const char *rep(char c, int n)
{
    memset(fill, c, (size_t)n);
    fill[n] = '\0';
    return fill;
}

static int parse(const char *text)
{
    return prof_parse(text, (unsigned)strlen(text), &pr, err, sizeof err);
}

/* Puts `text` in pr's buffer as a file read from disk would be, and parses it. */
static int open_text(const char *text)
{
    pr.len = (unsigned)strlen(text);
    _fmemcpy(pr.text, text, pr.len);
    return prof_parse(pr.text, pr.len, &pr, err, sizeof err);
}

/* prof_format of pr into `got` (NUL-ended). Returns its byte count or -1. */
static int format(void)
{
    int n = prof_format(&pr, pr.out, PROF_FILE_MAX + 1);

    if (n >= 0) {
        _fmemcpy(got, pr.out, (unsigned)n);
        got[n] = '\0';
    }
    return n;
}

/* Opens `text`, gives it `title` and checks the formatted file is `want`. */
static int retitled(const char *text, const char *title, const char *want)
{
    if (open_text(text) < 0) return 0;
    strcpy(pr.title, title);
    return format() == (int)strlen(want) && strcmp(got, want) == 0;
}

static int roundtrip(const char *text)
{
    return open_text(text) == 0 && format() == (int)strlen(text) && strcmp(got, text) == 0;
}

/* Does sound i of pr have these fields? */
static int sound_is(int i, const char *patch_name, const char *name, const char *desc, unsigned pitch, int described)
{
    const Sound __far *s = &pr.sound[i];

    return _fstrcmp(s->patch, patch_name) == 0 && _fstrcmp(s->name, name) == 0 && _fstrcmp(s->desc, desc) == 0 &&
           s->pitch == pitch && s->described == described && s->changed == 0;
}

/* A near copy of sound i's voice, for patch_equal. */
static const Patch *voice_of(const Profile *p, int i, Patch *copy)
{
    _fmemcpy(copy, &p->sound[i].voice, sizeof *copy);
    return copy;
}

/* A [SOUND] of ENGINE with these lines after it: 0 when the file parses, else -1. */
static int engine_sound(const char *lines)
{
    sprintf(buf, HEAD SOUND_ENGINE "%s\r\n", lines);
    return parse(buf);
}

/* The PITCH= a [SOUND] with this value gets, or -1 when it is refused. */
static long pitch_of(const char *value)
{
    sprintf(buf, HEAD SOUND_ENGINE "PITCH=%s\r\n", value);
    return parse(buf) < 0 ? -1L : (long)pr.sound[0].pitch;
}

/* A profile that plays `count` patches, P1 up, each in a rule of its own. */
static int plays(int count)
{
    int k;

    strcpy(buf, "[PROFILE]\r\nFORMAT=1\r\n");
    for (k = 1; k <= count; k++) sprintf(buf + strlen(buf), "[RULE]\r\nSTEP=NOTE\r\nPATCH=P%d\r\n", k);
    return parse(buf);
}

static long slurp(const char *path, char *dst, unsigned max)
{
    return dos_read_file(path, dst, max);
}

/* Are the two files byte for byte the same? */
static int same_file(const char *a, const char *b)
{
    long na = slurp(a, file_a, sizeof file_a);
    long nb = slurp(b, file_b, sizeof file_b);

    return na >= 0 && na == nb && memcmp(file_a, file_b, (size_t)na) == 0;
}

static void put_file(const char *path, const char *body)
{
    FILE *f = fopen(path, "wb");

    if (f != NULL) {
        fputs(body, f);
        fclose(f);
    }
}

/* Copies the staged factory GPC into `dir`, as a player's copy of it. */
static void copy_gpc(const char *dir)
{
    char from[60];
    char to[60];
    unsigned i;

    dos_make_dir(dir);
    for (i = 0; i < sizeof gpc_files / sizeof gpc_files[0]; i++) {
        sprintf(from, GPC_DIR "\\%s", gpc_files[i]);
        sprintf(to, "%s\\%s", dir, gpc_files[i]);
        dos_copy_file(from, to);
    }
}

/* Deletes what the cases put in a copy of GPC, and the folder. */
static void remove_tree(const char *dir)
{
    char path[60];
    unsigned i;

    for (i = 0; i < sizeof gpc_files / sizeof gpc_files[0]; i++) {
        sprintf(path, "%s\\%s", dir, gpc_files[i]);
        remove(path);
    }
    sprintf(path, "%s\\GPC2.RBG", dir);
    remove(path);
    dos_remove_dir(dir);
}

int main(void)
{
    long n;
    long m;
    int at;
    int i;

    t_case("prof_init");
    t_checkl(prof_init(&pr), 0, "init");
    t_checkl(prof_init(&other), 0, "another profile");
    t_checkl(prof_init(&pr), 0, "a second call keeps what it has");

    t_case("the staged factory GPC");
    t_checkl(prof_load(&pr, GPC_DIR, "FACTORY", "GPC", err, sizeof err), 0, err);
    t_check(strcmp(pr.folder, "FACTORY") == 0 && strcmp(pr.name, "GPC") == 0, "where it was read from");
    t_check(strcmp(pr.title, "Grand Prix Circuit") == 0, pr.title);
    t_checkl(pr.nsounds, 6, "six sounds");
    t_check(sound_is(0, "INTRO", "Intro music", "The intro and the trophy screen", 0x1922, 1), "INTRO");
    t_check(sound_is(1, "MENU", "Menu music", "The menus", 0x1521, 1), "MENU");
    t_check(sound_is(2, "ENGINE", "Engine", "The whole race", 0xC22E, 1), "ENGINE");
    t_check(sound_is(3, "LIGHTS", "Start lights", "The red, yellow and green lights", 0x11D6, 1), "LIGHTS");
    t_check(sound_is(4, "SQUEAL", "Squeal", "Tire squeals and gear changes", 0x094C, 1), "SQUEAL");
    t_check(sound_is(5, "FALLBK", "Other sounds", "Anything the profile doesn't recognize", 0, 1), "FALLBK, the default patch, last");

    t_case("the voices come from the patch files");
    for (i = 0; i < pr.nsounds; i++) {
        char path[60];
        char name[9];

        _fstrcpy(name, pr.sound[i].patch);
        sprintf(path, GPC_DIR "\\%s.RBP", name);
        if (patch_read(path, &patch, err, sizeof err) < 0 || !patch_equal(&patch, voice_of(&pr, i, &voice_a)) ||
            _fstrcmp(pr.sound[i].voice.name, name) != 0) {
            t_check(0, name);
        }
    }
    t_check(pr.sound[2].voice.v2.op[0].v[P_AR] != 0 || pr.sound[2].voice.v2.op[1].v[P_OL] != 0, "ENGINE is not empty");

    t_case("round trip of the factory file");
    n = slurp(GPC_DIR "\\GPC.RBG", orig, sizeof orig - 1);
    orig[n] = '\0';
    t_checkl(format(), n, "the same length");
    t_check(strcmp(got, orig) == 0, "the same bytes");
    t_checkl(pr.len, n, "the text kept");

    t_case("round trips, CRLF and LF");
    t_check(roundtrip(HEAD SOUND_ENGINE "NAME=Eng\r\n"), "CRLF");
    t_check(roundtrip("[PROFILE]\nFORMAT=1\nNAME=Plain\nDEFAULT=A\n\n; note\n[SOUND]\nPATCH=A\n"), "LF");
    t_check(roundtrip("[PROFILE]\r\nname = Mixed  \nDEFAULT=A\r\n  [ sound ]  \r\n\tpatch\t=\ta\r\n"), "mixed ends, odd spacing and case");
    t_check(roundtrip("[PROFILE]\nNAME=Last"), "no final line end");

    t_case("a profile with no [SOUND] sections");
    t_checkl(open_text("[PROFILE]\r\nFORMAT=1\r\nDEFAULT=FALLBK\r\n[RULE]\r\nSTEP=NOTE\r\nPATCH=INTRO\r\n"
                       "[RULE]\r\nSTEP=NOTE\r\nPATCH=menu\r\n[EFFECT]\r\nPITCH=1000\r\nPATCH=Intro\r\n"), 0, err);
    t_checkl(pr.nsounds, 3, "each patch played, once");
    t_check(sound_is(0, "FALLBK", "FALLBK", "", 0, 0) && sound_is(1, "INTRO", "INTRO", "", 0, 0) &&
            sound_is(2, "MENU", "MENU", "", 0, 0), "first-seen order, the file names, no description, no pitch");
    t_check(pr.title[0] == '\0', "no NAME= is an empty title");

    t_case("screen order: the [SOUND]s in file order, then the rest");
    t_checkl(open_text("[PROFILE]\r\nFORMAT=1\r\nDEFAULT=C\r\n[RULE]\r\nSTEP=NOTE\r\nPATCH=A\r\n[RULE]\r\nSTEP=NOTE\r\nPATCH=B\r\n"
                       "[EFFECT]\r\nPITCH=1000\r\nPATCH=D\r\n"
                       "[SOUND]\r\nPATCH=B\r\nNAME=Bee\r\n[SOUND]\r\nPATCH=A\r\nNAME=Ay\r\nDESCRIPTION=Plays a\r\nPITCH=100h\r\n"), 0, err);
    t_checkl(pr.nsounds, 4, "four");
    t_check(sound_is(0, "B", "Bee", "", 0, 1) && sound_is(1, "A", "Ay", "Plays a", 0x100, 1) && sound_is(2, "C", "C", "", 0, 0) &&
            sound_is(3, "D", "D", "", 0, 0), "B, A, then C and D in the order played");
    t_checkl(open_text("[SOUND]\r\nPATCH=X\r\nNAME=Early\r\n[PROFILE]\r\nFORMAT=1\r\n[RULE]\r\nSTEP=NOTE\r\nPATCH=X\r\n"), 0, err);
    t_check(pr.nsounds == 1 && sound_is(0, "X", "Early", "", 0, 1), "a [SOUND] before the rules that play its patch");
    t_checkl(open_text("[PROFILE]\r\nDEFAULT=X\r\n[SOUND]\r\nPATCH=X\r\nDESCRIPTION=No name\r\n"), 0, err);
    t_check(sound_is(0, "X", "X", "No name", 0, 1), "a [SOUND] with no NAME= takes the file name");

    t_case("[SOUND] names and descriptions");
    sprintf(line, "NAME=%s", rep('N', 14));
    t_checkl(engine_sound(line), 0, "a 14-character NAME");
    t_check(sound_is(0, "ENGINE", rep('N', 14), "", 0, 1), "kept whole");
    sprintf(line, "NAME=%s", rep('N', 15));
    t_checkl(engine_sound(line), -1, "a 15-character NAME is refused");
    t_check(strstr(err, "line 6") != NULL && strstr(err, "NAME") != NULL && strstr(err, "14") != NULL, err);
    t_checkl(engine_sound("NAME="), -1, "an empty NAME");
    t_checkl(engine_sound("NAME=a\r\nNAME=b"), -1, "NAME twice");
    sprintf(line, "DESCRIPTION=%s", rep('d', 53));
    t_checkl(engine_sound(line), 0, "a 53-character DESCRIPTION");
    t_check(sound_is(0, "ENGINE", "ENGINE", rep('d', 53), 0, 1), "kept whole");
    sprintf(line, "DESCRIPTION=%s", rep('d', 54));
    t_checkl(engine_sound(line), -1, "a 54-character DESCRIPTION is refused");
    t_checkl(engine_sound("DESCRIPTION="), 0, "an empty DESCRIPTION");
    t_checkl(engine_sound("DESCRIPTION=a\r\nDESCRIPTION=b"), -1, "DESCRIPTION twice");
    t_checkl(engine_sound("COLOUR=blue\r\nlooks like = anything"), 0, "unknown keys are skipped");

    t_case("[SOUND] PITCH is a count as ReBeep reads one");
    t_checkl(pitch_of("1"), 1, "1");
    t_checkl(pitch_of("65535"), 65535L, "65535");
    t_checkl(pitch_of("65536"), -1, "65536 is refused");
    t_checkl(pitch_of("0"), -1, "an explicit 0 is refused");
    t_checkl(pitch_of("0000"), -1, "so is 0000");
    t_checkl(pitch_of("0H"), -1, "and 0H");
    t_checkl(pitch_of("00065535"), 65535L, "leading zeros");
    t_checkl(pitch_of("1922h"), 0x1922, "hex, trailing h");
    t_checkl(pitch_of("C22EH"), 0xC22E, "hex, trailing H, a letter first");
    t_checkl(pitch_of("ffffh"), 65535L, "FFFFh in lower case");
    t_checkl(pitch_of("0001H"), 1, "hex with leading zeros");
    t_checkl(pitch_of("10000H"), -1, "10000H is over 65535");
    t_checkl(pitch_of("12G0H"), -1, "a bad hex digit");
    t_checkl(pitch_of("1A"), -1, "a hex digit without the H");
    t_checkl(pitch_of("H"), -1, "an H alone");
    t_checkl(pitch_of(""), -1, "an empty value");
    t_checkl(pitch_of("12 34"), -1, "two numbers");
    t_checkl(pitch_of("-5"), -1, "a sign");
    t_checkl(pitch_of("  300  "), 300, "spaces around the value");
    t_checkl(engine_sound("NAME=E"), 0, "no PITCH");
    t_checkl(pr.sound[0].pitch, 0, "means none");
    t_checkl(engine_sound("PITCH=5\r\nPITCH=6"), -1, "PITCH twice");

    t_case("[SOUND] refusals: its patch");
    t_checkl(parse(HEAD "[SOUND]\r\nNAME=No patch\r\n"), -1, "no PATCH");
    t_check(strstr(err, "no PATCH") != NULL, err);
    t_checkl(parse(HEAD "[SOUND]\r\nPATCH=ENGINX\r\n"), -1, "a patch the profile does not play");
    t_check(strcmp(err, "[SOUND] ENGINX: not a patch this profile plays") == 0, err);
    t_checkl(parse(HEAD SOUND_ENGINE "[SOUND]\r\nPATCH=engine\r\n"), -1, "a second [SOUND] for the same patch, in any case");
    t_check(strstr(err, "ENGINE") != NULL && strstr(err, "twice") != NULL, err);
    t_checkl(parse(HEAD "[SOUND]\r\nPATCH=A.B\r\n"), -1, "a patch name with a dot");
    t_checkl(parse(HEAD "[SOUND]\r\nPATCH=12\r\n"), -1, "an all-digit patch name");
    t_checkl(parse(HEAD "[SOUND]\r\nPATCH=TOOLONGNAME\r\n"), -1, "nine characters");
    t_checkl(parse(HEAD "[SOUND]\r\nPATCH=A\\B\r\n"), -1, "a folder in the name");
    t_checkl(engine_sound("PATCH=ENGINE"), -1, "PATCH twice");
    t_checkl(parse(HEAD SOUND_ENGINE), 0, "the plain one is fine");

    t_case("the patches a profile plays");
    t_checkl(parse("[PROFILE]\r\nDEFAULT=bad.name\r\n"), -1, "a bad DEFAULT");
    t_checkl(parse("[RULE]\r\nPATCH=A\r\n[PROFILE]\r\nFORMAT=1\r\n"), 0, "a rule before [PROFILE] still plays its patch");
    t_checkl(pr.nsounds, 1, "counted");
    t_checkl(parse("[PROFILE]\r\n[RULE]\r\nPATCH=A\r\n[PATCHES]\r\nPATCH=B\r\n[OTHER]\r\nDEFAULT=C\r\n"), 0, "unknown sections");
    t_checkl(pr.nsounds, 1, "play nothing");
    t_checkl(plays(8), 0, "8 patches");
    t_checkl(pr.nsounds, 8, "8 sounds");
    t_checkl(plays(9), -1, "9 patches are refused");
    t_check(strstr(err, "8") != NULL && strstr(err, "patches") != NULL, err);
    t_checkl(parse("[PROFILE]\r\nDEFAULT=P1\r\n[RULE]\r\nPATCH=p1\r\n[EFFECT]\r\nPATCH=P1\r\n"), 0, "the same patch is one");
    t_checkl(pr.nsounds, 1, "once");

    t_case("the file's lines and sections");
    t_checkl(parse("[PROFILE\r\nFORMAT=1\r\n"), -1, "a header with no ]");
    t_check(strstr(err, "line 1") != NULL, err);
    t_checkl(parse("[PROFILE]\r\n[PROFILE]\r\n"), -1, "[PROFILE] twice");
    t_checkl(parse("FORMAT=1\r\n"), -1, "no [PROFILE]");
    t_checkl(parse("[PROFILE]\r\n; [SOUND]\r\n; PATCH=NOPE\r\n"), 0, "comment lines are skipped");
    t_checkl(parse("[PROFILE]\r\nDEFAULT=A\r\nnot a key line\r\n[Sound]\r\nPatch = a\r\nName = Lower\r\n"), 0, "any case, no = is skipped");
    t_check(sound_is(0, "A", "Lower", "", 0, 1), "keys and sections in any case");

    t_case("the Title");
    sprintf(buf, "[PROFILE]\r\nNAME=%s\r\n", rep('T', 24));
    t_checkl(parse(buf), 0, "24 characters");
    t_checkl(strlen(pr.title), 24, "kept whole");
    sprintf(buf, "[PROFILE]\r\nNAME=%s\r\n", rep('T', 25));
    t_checkl(parse(buf), -1, "25 characters are refused");
    t_checkl(parse("[PROFILE]\r\nNAME=\r\n"), -1, "an empty one");
    t_checkl(parse("[PROFILE]\r\nNAME=a\tb\r\n"), -1, "a control character");
    t_checkl(parse("[PROFILE]\r\nNAME=a\x7F" "b\r\n"), -1, "DEL");
    t_checkl(parse("[PROFILE]\r\nNAME=a\r\nNAME=b\r\n"), -1, "twice");
    t_checkl(parse("[PROFILE]\r\n  nAmE  =   Spaced out   \r\n"), 0, "key case and spaces");
    t_check(strcmp(pr.title, "Spaced out") == 0, pr.title);
    t_checkl(parse("[PROFILE]\r\n[RULE]\r\nNAME=Rule\r\nSTEP=NOTE\r\nPATCH=A\r\n"), 0, "a rule's NAME is not the title");
    t_check(pr.title[0] == '\0', "so the title is empty");

    t_case("[PROFILE] ORIGIN=");
    t_checkl(prof_load(&other, GPC_DIR, "FACTORY", "GPC", err, sizeof err), 0, err);
    t_check(strcmp(other.origin, "GPC") == 0, "the staged factory GPC names itself");
    t_checkl(parse("[PROFILE]\r\nORIGIN=gpc\r\n"), 0, "a name in any case");
    t_check(strcmp(pr.origin, "GPC") == 0, "is read upper case");
    t_checkl(parse("[PROFILE]\r\n  origin  =  A_1-b  \r\n"), 0, "key case and spaces");
    t_check(strcmp(pr.origin, "A_1-B") == 0, pr.origin);
    t_checkl(parse("[PROFILE]\r\nORIGIN=ABCDEFGH\r\n"), 0, "eight characters");
    t_check(strcmp(pr.origin, "ABCDEFGH") == 0, "are kept whole");
    t_checkl(parse("[PROFILE]\r\nFORMAT=1\r\n"), 0, "no line");
    t_check(pr.origin[0] == '\0', "is no origin: cleared on each parse");
    for (i = 0; i < 8; i++) {
        static const char *const bad[] = {"", "ABCDEFGHI", "12", "A B", "..\\X", "GPC\\X", "A.B", "G*"};

        sprintf(buf, "[PROFILE]\r\nORIGIN=%s\r\nDEFAULT=A\r\n", bad[i]);
        sprintf(line, "ORIGIN=%s is ignored, never a refusal", bad[i]);
        t_check(parse(buf) == 0 && pr.origin[0] == '\0' && pr.nsounds == 1, line);
    }
    t_checkl(parse("[PROFILE]\r\nORIGIN=BAD NAME\r\nORIGIN=one\r\nORIGIN=two\r\n"), 0, "a bad line, then two good ones");
    t_check(strcmp(pr.origin, "ONE") == 0, "the first valid line wins");
    t_checkl(parse("[PROFILE]\r\nFORMAT=1\r\n[RULE]\r\nORIGIN=GPC\r\nSTEP=NOTE\r\nPATCH=A\r\n"), 0, "in a rule");
    t_check(pr.origin[0] == '\0', "it is no origin: only [PROFILE] says where a profile came from");
    t_check(roundtrip("[PROFILE]\r\nFORMAT=1\r\nORIGIN=GPC\r\nNAME=Copy\r\nDEFAULT=A\r\n"), "prof_format keeps the line");
    strcpy(pr.title, "Retitled");
    t_check(format() > 0 && strstr(got, "ORIGIN=GPC\r\n") != NULL, "and a new Title keeps it");

    t_case("the file limit");
    strcpy(buf, "[PROFILE]\r\nFORMAT=1\r\n; ");
    n = (long)strlen(buf);
    memset(buf + n, 'x', PROF_FILE_MAX - (size_t)n);
    buf[PROF_FILE_MAX] = '\0';
    t_checkl(parse(buf), 0, "4,096 bytes");
    buf[PROF_FILE_MAX] = 'x';
    buf[PROF_FILE_MAX + 1] = '\0';
    t_checkl(parse(buf), -1, "4,097 bytes are refused");
    t_check(strstr(err, "4096") != NULL, err);

    t_case("prof_load on a 4,097-byte file");
    dos_make_dir("PRFTREE\\BIG");
    put_file("PRFTREE\\BIG\\BIG.RBG", buf);
    t_checkl(prof_load(&other, "PRFTREE\\BIG", "USER", "BIG", err, sizeof err), -1, "refused");
    t_check(strstr(err, "BIG.RBG") != NULL && strstr(err, "4096") != NULL, err);

    t_case("prof_format: the Title in place");
    t_check(retitled("[PROFILE]\r\nFORMAT=1\r\n  name =  Old name  \r\nDEFAULT=A\r\n", "New",
                     "[PROFILE]\r\nFORMAT=1\r\n  name =  New  \r\nDEFAULT=A\r\n"), "the value only: key, spaces, line end stay");
    t_check(retitled("[PROFILE]\nFORMAT=1\nNAME=Old\nDEFAULT=A\n", "A longer title", "[PROFILE]\nFORMAT=1\nNAME=A longer title\nDEFAULT=A\n"), "LF");
    t_check(retitled("[PROFILE]\nNAME=Old", "N", "[PROFILE]\nNAME=N"), "the last line, with no line end");
    t_check(retitled("; NAME=Comment\r\n[PROFILE]\r\nNAME=Old\r\n[SOUND]\r\nPATCH=A\r\nNAME=Snd\r\n[RULE]\r\nNAME=Rule\r\nPATCH=A\r\n", "X",
                     "; NAME=Comment\r\n[PROFILE]\r\nNAME=X\r\n[SOUND]\r\nPATCH=A\r\nNAME=Snd\r\n[RULE]\r\nNAME=Rule\r\nPATCH=A\r\n"),
            "no other NAME line changes");

    t_case("prof_format: no NAME= line");
    t_check(retitled("[PROFILE]\r\nFORMAT=1\r\n", "T", "[PROFILE]\r\nNAME=T\r\nFORMAT=1\r\n"), "one is written after the header, CRLF");
    t_check(retitled("[PROFILE]\nFORMAT=1\n", "T", "[PROFILE]\nNAME=T\r\nFORMAT=1\n"), "even in an LF file");
    t_check(retitled("[PROFILE]", "T", "[PROFILE]\r\nNAME=T\r\n"), "after a header with no line end");
    t_check(retitled("[RULE]\r\nNAME=Rule\r\nPATCH=A\r\n[PROFILE]\r\nFORMAT=1\r\n[RULE]\r\nSTEP=NOTE\r\nPATCH=A\r\n", "T",
                     "[RULE]\r\nNAME=Rule\r\nPATCH=A\r\n[PROFILE]\r\nNAME=T\r\nFORMAT=1\r\n[RULE]\r\nSTEP=NOTE\r\nPATCH=A\r\n"),
            "the profile's own section, not an earlier rule's");
    t_check(retitled("[PROFILE]\r\nFORMAT=1\r\n[RULE]\r\nNAME=Rule\r\nPATCH=A\r\n", "T",
                     "[PROFILE]\r\nNAME=T\r\nFORMAT=1\r\n[RULE]\r\nNAME=Rule\r\nPATCH=A\r\n"), "a later rule's NAME is not the title");
    t_check(retitled("[PROFILE]\r\nFORMAT=1\r\n", "", "[PROFILE]\r\nFORMAT=1\r\n"), "an empty title writes none");

    t_case("prof_format: refusals");
    t_checkl(open_text("[PROFILE]\r\nNAME=Old\r\n"), 0, err);
    strcpy(pr.title, "");
    t_checkl(format(), -1, "an empty title over a NAME= line");
    strcpy(pr.title, "a\tb");
    t_checkl(format(), -1, "a control character");
    strcpy(buf, "[PROFILE]\r\nFORMAT=1\r\n; ");
    n = (long)strlen(buf);
    memset(buf + n, 'x', PROF_FILE_MAX - 30 - (size_t)n);
    buf[PROF_FILE_MAX - 30] = '\0';
    t_checkl(open_text(buf), 0, "a file 30 bytes under the limit");
    strcpy(pr.title, rep('T', 24));
    t_checkl(format(), -1, "the new line takes it over 4,096");
    strcpy(pr.title, rep('T', 10));
    t_checkl(format(), PROF_FILE_MAX - 30 + 17, "a shorter title fits");

    t_case("prof_load: refusals");
    dos_make_dir("PRFTREE\\NOSND");
    put_file("PRFTREE\\NOSND\\NOSND.RBG", "[PROFILE]\r\nFORMAT=1\r\nDEFAULT=ENGINE\r\n[SOUND]\r\nPATCH=ENGINX\r\n");
    t_checkl(prof_load(&other, "PRFTREE\\NOSND", "USER", "NOSND", err, sizeof err), -1, "a [SOUND] for a patch not played");
    t_check(strstr(err, "ENGINX") != NULL && strstr(err, "not a patch this profile plays") != NULL, err);
    put_file("PRFTREE\\NOSND\\NOSND.RBG", "[PROFILE]\r\nFORMAT=1\r\nDEFAULT=ENGINE\r\n[SOUND]\r\nPATCH=ENGINE\r\nNAME=\r\n");
    t_checkl(prof_load(&other, "PRFTREE\\NOSND", "USER", "NOSND", err, sizeof err), -1, "a bad [SOUND]");
    t_check(strstr(err, "NOSND.RBG line 6") != NULL, err);
    put_file("PRFTREE\\NOSND\\NOSND.RBG", "[PROFILE]\r\nFORMAT=1\r\nDEFAULT=ENGINE\r\n");
    t_checkl(prof_load(&other, "PRFTREE\\NOSND", "USER", "NOSND", err, sizeof err), -1, "a patch with no file");
    t_check(strstr(err, "ENGINE.RBP") != NULL, err);
    put_file("PRFTREE\\NOSND\\ENGINE.RBP", "[PATCH]\r\nFORMAT=1\r\n[2OP]\r\nCONNECTION=XX\r\n");
    t_checkl(prof_load(&other, "PRFTREE\\NOSND", "USER", "NOSND", err, sizeof err), -1, "a bad patch");
    t_check(strstr(err, "ENGINE.RBP line 4") != NULL, err);
    t_checkl(prof_load(&other, "PRFTREE\\NOSND", "USER", "NOPE", err, sizeof err), -1, "no .RBG");
    t_check(strstr(err, "NOPE.RBG") != NULL, err);
    t_checkl(prof_load(&other, "PRFTREE\\NOSND", "USER", "no", err, sizeof err), -1, "a name that is not valid");
    t_checkl(prof_load(&other, "PRFTREE\\NOSND", "USER\\X", "NOSND", err, sizeof err), -1, "nor a folder");

    t_case("a copy of GPC with no [SOUND] sections opens by file names");
    copy_gpc("PRFTREE\\PLAIN");
    n = slurp(GPC_DIR "\\GPC.RBG", orig, sizeof orig - 1);
    orig[n] = '\0';
    *strstr(orig, "[SOUND]") = '\0';
    put_file("PRFTREE\\PLAIN\\GPC.RBG", orig);
    t_checkl(prof_load(&pr, "PRFTREE\\PLAIN", "USER", "GPC", err, sizeof err), 0, err);
    t_checkl(pr.nsounds, 6, "six sounds");
    t_check(sound_is(0, "FALLBK", "FALLBK", "", 0, 0) && sound_is(1, "INTRO", "INTRO", "", 0, 0) &&
            sound_is(2, "MENU", "MENU", "", 0, 0) && sound_is(3, "ENGINE", "ENGINE", "", 0, 0) &&
            sound_is(4, "LIGHTS", "LIGHTS", "", 0, 0) && sound_is(5, "SQUEAL", "SQUEAL", "", 0, 0), "in the order GPC plays them");
    t_check(strcmp(pr.title, "Grand Prix Circuit") == 0, "the title is still read");

    t_case("a [SOUND] naming a patch GPC does not play");
    put_file("PRFTREE\\PLAIN\\GPC.RBG", strcat(strcpy(buf, orig), "\r\n[SOUND]\r\nPATCH=ENGINX\r\nNAME=Nope\r\n"));
    t_checkl(prof_load(&pr, "PRFTREE\\PLAIN", "USER", "GPC", err, sizeof err), -1, "refused");
    t_check(strstr(err, "ENGINX") != NULL && strstr(err, "not a patch this profile plays") != NULL, err);
    remove_tree("PRFTREE\\PLAIN");

    t_case("prof_write saves only the changed sounds");
    copy_gpc("PRFTREE\\GPC");
    t_checkl(prof_load(&pr, "PRFTREE\\GPC", "USER", "GPC", err, sizeof err), 0, err);
    t_check(strcmp(pr.folder, "USER") == 0, "read as a USER profile");
    pr.sound[2].voice.v2.op[0].v[P_AR] = (unsigned char)(pr.sound[2].voice.v2.op[0].v[P_AR] ^ 5);
    pr.sound[2].changed = 1;
    strcpy(pr.title, "My Grand Prix");
    t_checkl(prof_write(&pr, "PRFTREE\\GPC"), 0, "write");
    t_checkl(pr.sound[2].changed, 0, "the mark is cleared");
    t_check(!same_file("PRFTREE\\GPC\\ENGINE.RBP", GPC_DIR "\\ENGINE.RBP"), "ENGINE.RBP was rewritten");
    t_check(same_file("PRFTREE\\GPC\\INTRO.RBP", GPC_DIR "\\INTRO.RBP") && same_file("PRFTREE\\GPC\\MENU.RBP", GPC_DIR "\\MENU.RBP") &&
            same_file("PRFTREE\\GPC\\FALLBK.RBP", GPC_DIR "\\FALLBK.RBP") && same_file("PRFTREE\\GPC\\LIGHTS.RBP", GPC_DIR "\\LIGHTS.RBP") &&
            same_file("PRFTREE\\GPC\\SQUEAL.RBP", GPC_DIR "\\SQUEAL.RBP"), "the five unchanged patch files are the same bytes");
    t_checkl(prof_load(&other, "PRFTREE\\GPC", "USER", "GPC", err, sizeof err), 0, err);
    t_check(strcmp(other.title, "My Grand Prix") == 0, other.title);
    t_check(patch_equal(voice_of(&other, 2, &voice_a), voice_of(&pr, 2, &voice_b)), "the edited voice reads back");
    t_check(strcmp(other.origin, "GPC") == 0, "ORIGIN= is still there after a save");
    t_checkl(other.nsounds, 6, "the sounds are the same");
    t_check(_fstrcmp(other.sound[2].name, "Engine") == 0 && other.sound[2].pitch == 0xC22E, "with their names and pitches");

    t_case("the .RBG differs only in the title line");
    n = slurp(GPC_DIR "\\GPC.RBG", orig, sizeof orig - 1);
    orig[n] = '\0';
    at = (int)(strstr(orig, "NAME=Grand Prix Circuit") - orig) + 5;
    sprintf(buf, "%.*s%s%s", at, orig, "My Grand Prix", orig + at + 18);
    m = slurp("PRFTREE\\GPC\\GPC.RBG", got, sizeof got - 1);
    t_checkl(m, n - 18 + 13, "the length");
    got[m] = '\0';
    t_check(strcmp(got, buf) == 0, "every other byte, the [SOUND]s and comments too");

    t_case("prof_write again: the .RBG alone");
    t_checkl(format(), m, "the saved text formats to itself");
    strcpy(pr.title, "Third");
    remove("PRFTREE\\GPC\\ENGINE.RBP");
    t_checkl(prof_write(&pr, "PRFTREE\\GPC"), 0, "write");
    t_check(!dos_is_file("PRFTREE\\GPC\\ENGINE.RBP"), "a sound with no mark is not written");
    t_check(!dos_is_file("PRFTREE\\GPC\\GPC.BAK") && !dos_is_file("PRFTREE\\GPC\\GPC.$$$"), "no scratch file is left");
    m = slurp("PRFTREE\\GPC\\GPC.RBG", got, sizeof got - 1);
    got[m] = '\0';
    t_check(strstr(got, "NAME=Third\r\n") != NULL && strstr(got, "My Grand") == NULL, "the new title, once");

    t_case("prof_write: a title line it inserted is found again");
    dos_make_dir("PRFTREE\\NONAME");
    t_checkl(open_text("[PROFILE]\r\nFORMAT=1\r\n"), 0, err);
    strcpy(pr.name, "NONAME");
    strcpy(pr.title, "T1");
    t_checkl(prof_write(&pr, "PRFTREE\\NONAME"), 0, "write");
    strcpy(pr.title, "Second one");
    t_checkl(prof_write(&pr, "PRFTREE\\NONAME"), 0, "write again");
    m = slurp("PRFTREE\\NONAME\\NONAME.RBG", got, sizeof got - 1);
    got[m] = '\0';
    t_check(strcmp(got, "[PROFILE]\r\nNAME=Second one\r\nFORMAT=1\r\n") == 0, got);
    remove("PRFTREE\\NONAME\\NONAME.RBG");
    dos_remove_dir("PRFTREE\\NONAME");

    t_case("prof_write under a new name");
    dos_copy_file(GPC_DIR "\\ENGINE.RBP", "PRFTREE\\GPC\\ENGINE.RBP");
    t_checkl(prof_load(&pr, "PRFTREE\\GPC", "USER", "GPC", err, sizeof err), 0, err);
    dos_make_dir("PRFTREE\\GPC2");
    strcpy(pr.name, "GPC2");
    pr.sound[0].changed = 1;
    t_checkl(prof_write(&pr, "PRFTREE\\GPC2"), 0, "write");
    t_check(dos_is_file("PRFTREE\\GPC2\\GPC2.RBG") && dos_is_file("PRFTREE\\GPC2\\INTRO.RBP"), "GPC2.RBG and the changed sound");
    m = slurp("PRFTREE\\GPC2\\GPC2.RBG", got, sizeof got - 1);
    got[m] = '\0';
    t_check(strstr(got, "\r\nORIGIN=GPC\r\n") != NULL, "the copy keeps ORIGIN=");
    t_check(!dos_is_file("PRFTREE\\GPC2\\GPC.RBG") && !dos_is_file("PRFTREE\\GPC2\\MENU.RBP"), "nothing else");

    t_case("prof_write refuses before writing anything");
    strcpy(pr.title, "a\tb");
    pr.sound[1].changed = 1;
    t_checkl(prof_write(&pr, "PRFTREE\\GPC2"), -1, "a title with a control character");
    t_checkl(pr.sound[1].changed, 1, "the mark stays");
    t_check(!dos_is_file("PRFTREE\\GPC2\\MENU.RBP"), "and the sound is not written");

    prof_free(&pr);
    prof_free(&other);
    t_check(pr.sound == NULL && pr.text == NULL && pr.out == NULL, "prof_free clears");

    remove("PRFTREE\\BIG\\BIG.RBG");
    dos_remove_dir("PRFTREE\\BIG");
    remove("PRFTREE\\NOSND\\NOSND.RBG");
    remove("PRFTREE\\NOSND\\ENGINE.RBP");
    dos_remove_dir("PRFTREE\\NOSND");
    remove("PRFTREE\\GPC2\\INTRO.RBP");
    remove_tree("PRFTREE\\GPC");
    remove_tree("PRFTREE\\GPC2");
    dos_remove_dir("PRFTREE");

    return t_done();
}
