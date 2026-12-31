#pragma once

/* product_version.h -- the released product version, shared by the updater
 * and the CIA build.
 *
 * This is deliberately separate from ui/version.h: PXMPV there is the
 * multiplayer protocol version, not the release number. The three values are
 * packed into the CIA title version as
 *   (major << 10) | (minor << 4) | micro
 * so major and minor are limited to 63 and micro to 15. Keep this file the
 * single source of truth.
 *
 * TWO things read it, and they must agree:
 *   - the updater's local version triple (this file directly), which the
 *     library compares against a remote release tag;
 *   - the CIA title version (Makefile.3ds packs it and writes it into the
 *     RSF's "RemasterVersion:"), which is what AM compares when it installs
 *     a CIA over a running title. AM refuses an install whose title version
 *     is not newer than the installed one, so every release must bump this
 *     file — a build that ships with the same version cannot be updated to.
 *
 * makerom v0.18.4 ignores its own -ver option; the RSF line is what counts.
 * tools/validate_titleid.py --version checks the built CIA for it.
 */

#define FORSAKEN_PRODUCT_VERSION_MAJOR 1
#define FORSAKEN_PRODUCT_VERSION_MINOR 21
#define FORSAKEN_PRODUCT_VERSION_MICRO 12

#define FORSAKEN_PRODUCT_VERSION_STRING "1.21.12"
