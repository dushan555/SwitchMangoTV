# Run in the devkitPro environment with the packages from scripts/build_switch.sh.
.PHONY: all
all:
	cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILTIN_NSP=OFF -DPLATFORM_SWITCH=ON -DBRLS_UNITY_BUILD=ON -DCMAKE_UNITY_BUILD_BATCH_SIZE=16
	cmake --build build --target SwitchMangoTV.nro -j2
	cp build/SwitchMangoTV.nro SwitchMangoTV.nro
