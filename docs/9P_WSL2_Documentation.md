
# The 9P Protocol and its Integration with Windows Subsystem for Linux 2 (WSL2)

## Introduction to the 9P Protocol

The 9P protocol, a cornerstone of the Plan 9 from Bell Labs operating system, provides a simple yet powerful mechanism for accessing resources as files. Its design philosophy, "everything is a file," allows for a unified and transparent approach to resource sharing across a network. Unlike other network file system protocols, 9P is not limited to files; it can represent any resource, including devices, services, and even application interfaces, as a file hierarchy. This abstraction simplifies development and promotes a consistent interaction model for both local and remote resources.

The protocol operates on a client-server model where clients send requests (T-messages) to a server, which in turn responds with replies (R-messages). The communication is based on a set of simple, well-defined messages for navigating the file hierarchy, creating, reading, writing, and removing files. The most widely used version of the protocol is 9P2000, which introduced several enhancements and is the basis for most modern implementations.

## The 9P2000 Protocol Specification

9P2000 defines a set of messages for client-server communication. Each message has a specific type and a set of parameters. The following table summarizes the core message types and their functions:

| Message Type | Description |
| :--- | :--- |
| `Tversion` / `Rversion` | Negotiates the protocol version and message size. |
| `Tauth` / `Rauth` | Authenticates a user to the server. |
| `Tattach` / `Rattach` | Establishes a connection to a file tree on the server. |
| `Twalk` / `Rwalk` | Traverses the file hierarchy. |
| `Topen` / `Ropen` | Prepares a file for I/O operations. |
| `Tcreate` / `Rcreate` | Creates a new file or directory. |
| `Tread` / `Rread` | Reads data from a file. |
| `Twrite` / `Rwrite` | Writes data to a file. |
| `Tclunk` / `Rclunk` | Closes a file handle (fid). |
| `Tremove` / `Rremove` | Removes a file from the server. |
| `Tstat` / `Rstat` | Retrieves file attributes. |
| `Twstat` / `Rwstat` | Modifies file attributes. |
| `Tflush` / `Rflush` | Aborts a pending request. |
| `Rerror` | Returns an error message. |

> The full 9P2000 protocol specification can be found in the [Plan 9 Remote Resource Protocol (9p2000) RFC](https://ericvh.github.io/9p-rfc/rfc9p2000.html) [1].

## 9P Integration in WSL2

Windows Subsystem for Linux 2 (WSL2) utilizes the 9P protocol to facilitate file sharing between the Windows host and the Linux guest environment. In WSL2, the Linux kernel runs in a lightweight virtual machine, and the 9P protocol provides the communication channel for accessing files across the VM boundary. This integration allows users to seamlessly work with their Linux files from Windows applications and vice versa.

### Architecture

Microsoft has integrated a 9P file server directly into the init process of each WSL2 distribution. This server is responsible for handling file I/O requests from the Windows host. When a user accesses a Linux file from Windows (e.g., through File Explorer), the request is translated into a 9P message and sent to the 9P server running in the WSL2 instance. The server then performs the requested file operation on the EXT4 file system within the virtual hard disk (VHD) and returns the result to the Windows host.

This architecture provides a significant performance improvement over the previous implementation in WSL1, which relied on a translation layer between the Windows NT and Linux file systems. By using 9P, WSL2 achieves near-native file system performance for most operations.

> A detailed explanation of the WSL2 file system architecture can be found in the Microsoft Command Line Blog post: [A Deep Dive Into How WSL Allows Windows to Access Linux Files](https://devblogs.microsoft.com/commandline/a-deep-dive-into-how-wsl-allows-windows-to-access-linux-files/) [2].

### Performance Considerations

While the 9P file system in WSL2 offers excellent read performance, it has been observed to have some limitations, particularly with write-intensive workloads and large files. In such scenarios, alternative solutions like Samba may provide better performance. However, for most common development workflows, the 9P integration in WSL2 provides a fast and convenient way to work with files across both Windows and Linux environments.

## References

[1] E. Van Hensbergen, "Plan 9 Remote Resource Protocol 9p2000," Internet-Draft, March 2005. [Online]. Available: https://ericvh.github.io/9p-rfc/rfc9p2000.html

[2] C. Loewen, "A Deep Dive Into How WSL Allows Windows to Access Linux Files," Windows Command Line, May 30, 2019. [Online]. Available: https://devblogs.microsoft.com/commandline/a-deep-dive-into-how-wsl-allows-windows-to-access-linux-files/
