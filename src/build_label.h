/* The build name in the Tools page's middle header field (Pads view 6v, 2026-12-02: an install leaves no mark on
 * the card, so the unit shows which build it runs). This is the release's name: change it with each release.
 * build.sh uses it only for RELEASE=1; any other build gets its commit here (see build.sh), in build/label.txt. */
#ifndef BUILD_LABEL
#define BUILD_LABEL "Tanz a3"
#endif
