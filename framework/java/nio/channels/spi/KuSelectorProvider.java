package java.nio.channels.spi;

import java.io.IOException;
import java.net.InetAddress;
import java.net.InetSocketAddress;
import java.net.SocketOption;
import java.net.StandardSocketOptions;
import java.net.UnknownHostException;
import java.nio.channels.DatagramChannel;
import java.nio.channels.ServerSocketChannel;
import java.nio.channels.SocketChannel;
import libcore.io.KuNet;

final class KuSelectorProvider extends SelectorProvider {
    static final KuSelectorProvider INSTANCE = new KuSelectorProvider();

    interface PollableChannel {
        int nativeFd();
        boolean isConnectReady();
        boolean isWriteReady();
    }

    @Override
    public DatagramChannel openDatagramChannel() throws IOException {
        return new KuDatagramChannel(this);
    }

    @Override
    public AbstractSelector openSelector() throws IOException {
        return new KuSelector(this);
    }

    @Override
    public ServerSocketChannel openServerSocketChannel() throws IOException {
        return new KuServerSocketChannel(this);
    }

    @Override
    public SocketChannel openSocketChannel() throws IOException {
        return new KuSocketChannel(this);
    }

    static InetSocketAddress decodePeer(byte[] peer) {
        if (peer == null || peer.length < KuNet.PEER_BYTES) return null;
        int len = peer[0] & 0xff;
        if (len != 4 && len != 16) return null;
        byte[] raw = new byte[len];
        System.arraycopy(peer, 1, raw, 0, len);
        int port = ((peer[17] & 0xff) << 8) | (peer[18] & 0xff);
        try {
            return new InetSocketAddress(InetAddress.getByAddress(raw), port);
        } catch (UnknownHostException e) {
            return null;
        }
    }

    static void applySocketOption(int fd, SocketOption<?> name, Object value) {
        if (fd < 0 || name == null || value == null) return;
        if (name == StandardSocketOptions.SO_REUSEADDR && value instanceof Boolean) {
            KuNet.setOption(fd, KuNet.SOL_SOCKET, KuNet.SO_REUSEADDR, ((Boolean) value).booleanValue() ? 1 : 0);
        } else if (name == StandardSocketOptions.SO_KEEPALIVE && value instanceof Boolean) {
            KuNet.setOption(fd, KuNet.SOL_SOCKET, KuNet.SO_KEEPALIVE, ((Boolean) value).booleanValue() ? 1 : 0);
        } else if (name == StandardSocketOptions.SO_BROADCAST && value instanceof Boolean) {
            KuNet.setOption(fd, KuNet.SOL_SOCKET, KuNet.SO_BROADCAST, ((Boolean) value).booleanValue() ? 1 : 0);
        } else if (name == StandardSocketOptions.SO_SNDBUF && value instanceof Integer) {
            KuNet.setOption(fd, KuNet.SOL_SOCKET, KuNet.SO_SNDBUF, ((Integer) value).intValue());
        } else if (name == StandardSocketOptions.SO_RCVBUF && value instanceof Integer) {
            KuNet.setOption(fd, KuNet.SOL_SOCKET, KuNet.SO_RCVBUF, ((Integer) value).intValue());
        } else if (name == StandardSocketOptions.SO_LINGER && value instanceof Integer) {
            KuNet.setOption(fd, KuNet.SOL_SOCKET, KuNet.SO_LINGER, ((Integer) value).intValue());
        } else if (name == StandardSocketOptions.TCP_NODELAY && value instanceof Boolean) {
            KuNet.setOption(fd, KuNet.IPPROTO_TCP, KuNet.TCP_NODELAY, ((Boolean) value).booleanValue() ? 1 : 0);
        } else if (name == StandardSocketOptions.IP_TOS && value instanceof Integer) {
            KuNet.setOption(fd, KuNet.IPPROTO_IP, KuNet.IP_TOS, ((Integer) value).intValue());
        }
    }
}
