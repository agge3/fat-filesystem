FROM --platform=linux/amd64 archlinux:base-devel

SHELL ["/bin/bash", "-c"]

# this comes from LXC, where this breaks pacman. may not be needed
RUN sed -i 's/#DisableSandbox/DisableSandbox/g' /etc/pacman.conf

# update system
RUN pacman -Syu --noconfirm

# don't need base-devel, because we're using base-devel image
RUN pacman -S --noconfirm	\
	syslog-ng	\
	sudo	\
	vim

# use syslog not journald
RUN echo 'source s_sys { internal(); };' > /etc/syslog-ng/syslog-ng.conf &&	\
	echo 'destination d_all { file("/var/log/syslog"); };' >> /etc/syslog-ng/syslog-ng.conf &&	\
	echo 'log { source(s_sys); destination(d_all); };' >> /etc/syslog-ng/syslog-ng.conf

# make home and add to wheel group
RUN useradd -m fs &&	\
	usermod -aG wheel fs &&	\
	tee -a /etc/sudoers <<< 'fs ALL=(ALL) NOPASSWD: ALL' &&	\
	ln -s /bin/vim /bin/vi

# CREDIT: https://github.com/sickcodes/Docker-OSX/blob/master/Dockerfile
# Fixes issue with invalid GPG keys: update the archlinux-keyring package to get
# the latest keys, then remove and regenerate gnupg keys
RUN pacman -Sy archlinux-keyring --noconfirm &&	\
	rm -rf /etc/pacman.d/gnupg &&	\
	pacman-key --init &&	\
	pacman-key --populate archlinux

WORKDIR /home/fs/app
CMD [	\
	"/bin/bash", "-c", \
	"/home/fs/app/syslog.sh && " \
	"su - fs -c '/home/fs/app/entry.sh && exec bash'"
]
