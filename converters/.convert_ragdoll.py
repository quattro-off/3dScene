"""One-off converter: ragdoll profile typeV_human.xml -> typeV_human.json.

Mirrors the JSON schema read by ragdoll::loadRagdollProfileJson:
  ragdollProfile > skeleton / world / bodies[] / constraints[] / selfCollision[].
XML comments are dropped (JSON has no comments); all data is preserved.
"""
import json
import xml.etree.ElementTree as ET

SRC = r"V:\Lab\3dScene\plugins\ragdoll\profiles\typeV_human.xml"
DST = r"V:\Lab\3dScene\plugins\ragdoll\profiles\typeV_human.json"


def vec(text):
    return [float(tok) for tok in text.split()]


def num(text):
    return float(text.strip())


def integer(text):
    return int(text.strip())


def boolean(text):
    value = text.strip()
    if value == "true":
        return True
    if value == "false":
        return False
    raise ValueError(f"bad boolean {value!r}")


def find_child(parent, name):
    for child in parent:
        if child.tag == name:
            return child
    return None


def child_text(parent, name):
    child = find_child(parent, name)
    return None if child is None else (child.text or "").strip()


def convert_collider(elem):
    kind = elem.attrib["type"]
    out = {"type": kind}
    if kind == "box":
        out["halfExtents"] = vec(elem.attrib["halfExtents"])
    else:  # sphere, capsule
        out["radius"] = num(elem.attrib["radius"])
    if "position" in elem.attrib:
        out["position"] = vec(elem.attrib["position"])
    return out


def convert_limits(joint_type, elem):
    attrs = elem.attrib
    if joint_type == "sixDof":
        keys = ("flexionMin", "flexionMax", "lateralMin", "lateralMax", "twistMin", "twistMax")
    elif joint_type == "hinge":
        keys = ("min", "max")
    else:  # swingTwist
        keys = ("swingHalfAngle", "twistMin", "twistMax")
    return {key: num(attrs[key]) for key in keys}


def convert_body(elem):
    out = {}
    for key in ("id", "driver", "tip"):
        out[key] = elem.attrib[key]
    if "frame" in elem.attrib:
        out["frame"] = elem.attrib["frame"]
    out["mass"] = num(child_text(elem, "mass"))
    out["collider"] = convert_collider(find_child(elem, "collider"))
    for key in ("friction", "restitution", "maxLinearVelocity", "maxAngularVelocity"):
        text = child_text(elem, key)
        if text is not None:
            out[key] = num(text)
    damping = find_child(elem, "damping")
    if damping is not None:
        block = {}
        for key in ("linear", "angular"):
            if key in damping.attrib:
                block[key] = num(damping.attrib[key])
        out["damping"] = block
    inertia = find_child(elem, "inertia")
    if inertia is not None:
        out["inertia"] = {key: num(inertia.attrib[key])
                          for key in ("ixx", "ixy", "ixz", "iyy", "iyz", "izz")}
    return out


def convert_joint(elem):
    joint_type = elem.attrib["type"]
    out = {"parent": elem.attrib["parent"], "child": elem.attrib["child"], "type": joint_type}
    if "bend" in elem.attrib:
        out["bend"] = elem.attrib["bend"]
    out["limits"] = convert_limits(joint_type, find_child(elem, "limits"))
    return out


def main():
    root = ET.parse(SRC).getroot()
    assert root.tag == "ragdollProfile", f"root is {root.tag}"

    profile = {"version": integer(root.attrib["version"])}
    if "status" in root.attrib:
        profile["status"] = root.attrib["status"]
    profile["totalMass"] = num(root.attrib["totalMass"])

    skeleton = find_child(root, "skeleton")
    if skeleton is not None:
        block = {}
        for key in ("source",):
            if key in skeleton.attrib:
                block[key] = skeleton.attrib[key]
        for key in ("forward", "up"):
            if key in skeleton.attrib:
                block[key] = vec(skeleton.attrib[key])
        profile["skeleton"] = block

    world = find_child(root, "world")
    block = {}
    if world is not None:
        gravity = child_text(world, "gravity")
        if gravity is not None:
            block["gravity"] = vec(gravity)
        for key, cast in (("fixedTimestep", num), ("substeps", integer),
                          ("maxStepsPerFrame", integer)):
            text = child_text(world, key)
            if text is not None:
                block[key] = cast(text)
        stabilization = find_child(world, "stabilization")
        if stabilization is not None:
            block["stabilization"] = {
                key: num(child_text(stabilization, key))
                for key in ("linearSpeedThreshold", "angularSpeedThreshold",
                            "positionDeltaThreshold", "rotationDeltaThreshold",
                            "confirmationTime", "maxActiveTime", "killHeight")
                if child_text(stabilization, key) is not None}
        mass = find_child(world, "massStabilization")
        if mass is not None:
            sub = {}
            if "maxRatio" in mass.attrib:
                sub["maxRatio"] = num(mass.attrib["maxRatio"])
            if "enabled" in mass.attrib:
                sub["enabled"] = boolean(mass.attrib["enabled"])
            block["massStabilization"] = sub
    profile["world"] = block

    bodies = find_child(root, "bodies")
    profile["bodies"] = [convert_body(b) for b in bodies if b.tag == "body"]

    constraints = find_child(root, "constraints")
    profile["constraints"] = [convert_joint(j) for j in constraints if j.tag == "joint"]

    self_collision = find_child(root, "selfCollision")
    if self_collision is not None:
        profile["selfCollision"] = [{"a": e.attrib["a"], "b": e.attrib["b"]}
                                    for e in self_collision if e.tag == "disableCollision"]

    with open(DST, "w", encoding="utf-8", newline="\n") as handle:
        json.dump({"ragdollProfile": profile}, handle, indent=2, ensure_ascii=False)
        handle.write("\n")

    print(f"wrote {DST}")
    print(f"bodies={len(profile['bodies'])} joints={len(profile['constraints'])} "
          f"selfCollision={len(profile.get('selfCollision', []))}")
    assert len(profile["bodies"]) == 16, "expected 16 bodies"
    assert len(profile["constraints"]) == 15, "expected 15 joints"


if __name__ == "__main__":
    main()