
make
make SwitchMangoTV.nacp

mv build/exefs/main switch-hacbrewpack/exefs/main
mv build/exefs/main.npdm switch-hacbrewpack/exefs/main.npdm
mv SwitchMangoTV.nacp switch-hacbrewpack/control/control.nacp
cp ../../resources/icon/logo.png switch-hacbrewpack/logo/NintendoLogo.png
cp ../../resources/icon/icon.jpg switch-hacbrewpack/control/icon_AmericanEnglish.dat

cd switch-hacbrewpack || exit
hacbrewpack -k prod.keys --titleid 010f5d4d47000001 --titlename SwitchMangoTV --noromfs