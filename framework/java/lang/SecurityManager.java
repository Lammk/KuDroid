package java.lang;

import java.security.Permission;

/** Minimal SecurityManager type; Android does not enforce a Java SecurityManager. */
public class SecurityManager {

    public SecurityManager() {
    }

    public void checkPermission(Permission perm) {
    }

    public void checkPermission(Permission perm, Object context) {
    }

    public void checkRead(String file) {
    }

    public void checkWrite(String file) {
    }

    public void checkPropertyAccess(String key) {
    }

    public void checkPropertiesAccess() {
    }

    public void checkLink(String lib) {
    }

    public void checkExit(int status) {
    }
}
