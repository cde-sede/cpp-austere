#!/bin/sh
# Runs an x86-64 macOS program on Linux under Darling, with its output and exit
# status (128 + the signal that ended it): what `make test` runs tests with when
# CXX is tooling/macos/x86_64-macos-clang++.
#
#   tooling/darling.sh PROGRAM [ARGS...]
#
# Darling needs mount namespaces, which a container only gets with most of its
# confinement removed: it runs in a virtual machine instead (qemu with KVM). The
# machine sees the repository read-only, runs each program in a new writable
# directory that has an empty build/, and has no network; it serves every call
# until it powers off by itself after an hour (`tooling/darling.sh --stop` ends
# it sooner). It is built on first use in build/darling: an Ubuntu image and
# Darling's packages are downloaded, 360 MB, and checked against the sums below.
#
# Needs qemu-system-x86_64, qemu-img, cloud-localds, ssh, curl, unzip, flock, zig
# and access to /dev/kvm.

root=$(cd "$(dirname "$0")/.." && pwd)
state=$root/build/darling
IMAGE=https://cloud-images.ubuntu.com/minimal/releases/noble/release-20261211/ubuntu-24.04-minimal-cloudimg-amd64.img
IMAGE_SUM=998917f30f02a11770923b651ee0b8526b54096b375981b4b3d1fbf232e59b60
DARLING=https://github.com/darlinghq/darling/releases/download/v0.1.20260608/debs_20260608.zip
DARLING_SUM=27469ef3932da2e91dd7fb34b70e3628a3e54b7af9fb5480051f44af35eca1fd

guest() {
	ssh -q -o BatchMode=yes -o ConnectTimeout=5 -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null \
		-o ControlMaster=no -o ControlPath="$state/ssh" -i "$state/key" -p "$(cat "$state/port")" ca@127.0.0.1 "$@"
}

# fetch URL SUM FILE
fetch() {
	[ -f "$3" ] && return 0
	curl -sfL -o "$3.part" "$1" && echo "$2  $3.part" | sha256sum -c --quiet && mv "$3.part" "$3"
}

# boot NETWORK_OPTIONS: starts the machine and waits until it answers, for two minutes.
boot() {
	python3 -c 'import socket; s = socket.socket(); s.bind(("127.0.0.1", 0)); print(s.getsockname()[1])' > "$state/port"
	qemu-system-x86_64 -enable-kvm -cpu host -smp 4 -m 2048 -display none -serial "file:$state/serial.log" \
		-drive "file=$state/disk.qcow2,if=virtio" -drive "file=$state/seed.img,if=virtio,format=raw,readonly=on" \
		-nic "user,model=virtio-net-pci,hostfwd=tcp:127.0.0.1:$(cat "$state/port")-:22$1" \
		-virtfs "local,path=$root,mount_tag=ca,security_model=none,readonly=on" \
		-pidfile "$state/pid" -daemonize 9>&- || return 1
	tries=0
	until guest true; do
		tries=$((tries + 1))
		[ $tries -lt 60 ] || return 1
		sleep 2
	done
	# The connection every call shares.
	ssh -q -f -N -o BatchMode=yes -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null \
		-o ControlMaster=yes -o ControlPath="$state/ssh" -i "$state/key" -p "$(cat "$state/port")" ca@127.0.0.1 \
		</dev/null >/dev/null 2>&1 9>&-
}

# Synced then cut: Darling's server holds an orderly shutdown for a minute and a half.
halt() {
	guest 'sync; (sleep 1; sudo poweroff -f) >/dev/null 2>&1 &'
	tries=0
	while [ -f "$state/pid" ] && [ $tries -lt 30 ]; do
		tries=$((tries + 1))
		sleep 1
	done
	rm -f "$state/ssh"
}

build() {
	mkdir -p "$state/packages"
	fetch "$IMAGE" "$IMAGE_SUM" "$state/image" && fetch "$DARLING" "$DARLING_SUM" "$state/darling.zip" || return 1
	unzip -q -j -o "$state/darling.zip" '*/darling-core_*' '*/darling-system_*' '*/darling-cli_*' \
		'*/darling-cli-gui-common_*' '*/darling-cli-python2-common_*' -d "$state/packages" || return 1
	rm -f "$state/key" "$state/key.pub" "$state/disk.qcow2" "$state/ssh"
	ssh-keygen -q -t ed25519 -N '' -C ca-lib-darling -f "$state/key" || return 1
	printf '#cloud-config\nusers:\n  - name: ca\n    sudo: ALL=(ALL) NOPASSWD:ALL\n    shell: /bin/sh\n    ssh_authorized_keys: ["%s"]\n' \
		"$(cat "$state/key.pub")" > "$state/user-data"
	echo 'instance-id: ca-lib-darling' > "$state/meta-data"
	cloud-localds "$state/seed.img" "$state/user-data" "$state/meta-data" || return 1
	qemu-img create -q -f qcow2 -b "$state/image" -F qcow2 "$state/disk.qcow2" 12G || return 1
	zig cc -target x86_64-macos.11.0 -O1 "$root/tooling/macos/launch.c" -o "$state/launch" || return 1
	boot '' || return 1
	guest "cloud-init status --wait >/dev/null; sudo mkdir -p '$root' && sudo mount -t 9p -o trans=virtio,ro ca '$root' \
		&& sudo dpkg --add-architecture i386 && sudo apt-get update -qq \
		&& sudo DEBIAN_FRONTEND=noninteractive apt-get install -y -qq --no-install-recommends '$state'/packages/*.deb \
		&& sudo sed -i 's/^[[:space:]]*cp .*/:/' /usr/libexec/darling/private/etc/profile" || return 1
	halt
	touch "$state/built"
}

start() {
	[ -f "$state/built" ] || build || return 1
	rm -f "$state/ssh"
	boot ',restrict=on' || return 1
	# Darling's server outlives the call that starts it: kept off the connection's output.
	guest "sudo mount -t 9p -o trans=virtio,ro ca '$root'; sudo shutdown -P +60; \
		darling shell '/Volumes/SystemRoot$state/launch' </dev/null >/dev/null 2>&1"
	guest true
}

if [ "$1" = --stop ]; then
	[ -f "$state/pid" ] && halt
	exit 0
fi

program=$1
shift
case $program in
/*) ;;
*) program=$PWD/$program ;;
esac

if ! guest true 2>/dev/null; then
	mkdir -p "$state"
	(
		flock 9
		guest true 2>/dev/null || start
	) 9> "$state/lock" >&2 || exit 125
fi

mkdir -p "$state/run"
copy=$state/run/$$
python3 -I "$root/tooling/macos/round_segments.py" "$program" "$copy" || exit 125
quoted=
for argument in "/Volumes/SystemRoot$state/launch" "/Volumes/SystemRoot$copy" "$@"; do
	quoted="$quoted '$(printf '%s' "$argument" | sed "s/'/'\\\\''/g")'"
done
guest "work=\$(mktemp -d) && mkdir \$work/build && cd \$work && darling shell$quoted; status=\$?; rm -rf \$work; exit \$status"
status=$?
rm -f "$copy"
exit $status
