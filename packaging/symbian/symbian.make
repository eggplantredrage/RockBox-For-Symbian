#             __________               __   ___.
#   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
#   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
#   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
#   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
#                     \/            \/     \/    \/            \/
#
# Symbian S60 application packaging
# Copyright (C) 2026 Kevin LeBlanc (eggplant48)
#
# "make" builds the Rockbox core as one static library plus the codecs
# and plugins (ELF shared objects, loaded by lc-s60.c).
# "make s60" then copies the library into the SDK and runs abld to link
# rockbox.exe with the C++ shell in packaging/symbian/src.
# "make s60sis" also builds and signs the .sis (see build-sis.sh).

.SECONDEXPANSION: # $$(OBJ) is not populated until after this

S60DIR      := $(ROOTDIR)/packaging/symbian
S60_LIBDIR  := $(EPOCROOT)epoc32/release/armv5/urel
S60_LIB     := $(S60_LIBDIR)/rockboxcore.lib
S60_MRI     := $(BUILDDIR)/librockbox-s60.mri

# one archive with every object and library of the core. libgcc stays
# out: the SDK's link adds -lgcc after the system DLLs, so the exception
# unwinder comes from Symbian's runtime (drtaeabi), not from libgcc
$(BUILDDIR)/$(BINARY): $$(OBJ) $(FIRMLIB) $(VOICESPEEXLIB) $(CORE_LIBS)
	$(call PRINTS,AR $(@F))rm -f $@ $(S60_MRI); \
	echo "CREATE $@" > $(S60_MRI); \
	for o in $(filter %.o,$^); do echo "ADDMOD $$o" >> $(S60_MRI); done; \
	for l in $(filter %.a,$^); do echo "ADDLIB $$l" >> $(S60_MRI); done; \
	echo "SAVE" >> $(S60_MRI); echo "END" >> $(S60_MRI); \
	$(AR) -M < $(S60_MRI) && $(RANLIB) $@

S60_EXE     := $(EPOCROOT)epoc32/release/gcce/urel/rockbox.exe

# link the Symbian executable with the SDK. abld exits 0 even when the
# link fails, so check that a new rockbox.exe really came out.
s60: $(BUILDDIR)/$(BINARY)
	mkdir -p $(S60_LIBDIR)
	cp $(BUILDDIR)/$(BINARY) $(S60_LIB)
	rm -f $(S60_EXE)
	cd $(S60DIR)/group && bldmake bldfiles && abld build gcce urel
	@test -f $(S60_EXE) || { echo "rockbox.exe was not built, see the errors above"; exit 1; }

s60sis: s60 build
	$(S60DIR)/build-sis.sh "$(BUILDDIR)"

.PHONY: s60 s60sis
