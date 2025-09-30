## POSIX-Inspired FAT Filesystem with Freespace Manager

**Authors:**  
- [@agge3](https://github.com/agge3)  
- [@kpowkitty](https://github.com/kpowkitty)  

---

### Overview
This project implements a FAT filesystem with a custom **freespace manager** (not present in the original FAT) to satisfy assignment requirements.  
The system supports common POSIX-inspired commands for filesystem interaction.  

---

### Supported Commands
1. `ls`  
2. `cd`  
3. `rm`  
4. `cat`  
5. `touch`  
6. `mv`  
7. `cp2l`  
8. `cp2fs`  
9. `pwd`  

---

## Design
- Custom Freespace Manager tracks unused blocks efficiently.  
- Low-level API handles block allocation and deallocation.  
- High-level commands interact with the low-level API for full filesystem operations.  

---

### Testing
A custom test suite was developed with unit tests that validate functionality at both the low-level API and high-level command layers.  

---

## Skills Demonstrated
- Filesystem design and implementation  
- Low-level memory management  
- Unit testing and test-driven development  
- Command-line interface design  

