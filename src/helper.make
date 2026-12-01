UMAC_REPO = https://github.com/evansm7/umac
UMAC_COMMIT = b62d3c6e725ca2ac2224e710b3cee765dbc35e45

.PHONY: all patch prepare
all: umac_src

umac_src:
	git clone $(UMAC_REPO) $@
	cd $@ && git checkout -q $(UMAC_COMMIT) && git submodule update --init

patch: umac_src/.fp_patched
umac_src/.fp_patched: | umac_src
	patch -p1 -d umac_src < umac.patch
	touch $@

# generates Musashi's m68kops.c/.h with the host compiler
prepare: patch
	$(MAKE) -C umac_src prepare
