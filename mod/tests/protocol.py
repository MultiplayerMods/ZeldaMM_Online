"""Value-only ABI mirrored for ARM integration fixtures; checked against layout.json."""
import ctypes as c
U=c.c_uint32
class Model(c.Structure):
    _fields_=[('object_id',U),('cmb_index',U),('limb_count',U),('mesh_count',U),('scale',U*3),
      ('render_matrix',U*12),('limbs',(U*12)*32),('mesh_visible',U*4),('material_count',U),('materials',(U*94)*64),('material_banks',(U*2)*64)]
class Pose(c.Structure):
    _fields_=[(name,U)for name in 'seq valid age limb_count scene heartbeat format source_seq source_epoch reserved'.split()]+[
      ('limbs',(U*13)*32),('render_matrix',U*12),('position_bits',U*3),('root_valid',U),('root_matrix',U*12),
      ('mesh_count',U),('mesh_visible',U*4)]+[(name,U)for name in 'object_id cmb_index held_item shield mask room'.split()]+[
      ('scale',U*3),('attachment_count',U),('material_count',U),('materials',(U*94)*64),('material_banks',(U*2)*64),('attachments',Model*7),('horse_valid',U),('horse',Model)]+[(name,U)for name in 'time_seq time_valid time_day time_value'.split()]+[('time_cycle',U*3)]
class Song(c.Structure):
    _fields_=[(name,U)for name in 'kind song scene room form action day time target_id target_params'.split()]+[('target_home',U*3),('target_variant',U),('target_flag',U)]
class ReceivedSong(c.Structure):
    _fields_=[('peer_lo',U),('peer_hi',U),('sequence',U),('event',Song)]
class SongBus(c.Structure):
    _fields_=[(name,U)for name in 'enabled origin_lo origin_hi outgoing_write outgoing_read incoming_write incoming_read'.split()]+[('outgoing',Song*16),('incoming',ReceivedSong*16),('cycle_seq',U),('cycle',U*3)]+[(name,U)for name in 'applied ignored overflow last_kind last_result selection'.split()]
class Presence(c.Structure):
    _fields_=[(name,U)for name in 'seq valid heartbeat source_seq source_epoch'.split()]
class Bus(c.Structure):
    _fields_=[(name,U)for name in 'mod_heartbeat thread_result pose_seq player_guest context_guest'.split()]+[
      ('position_bits',U*3),('local_skeleton',Pose),('model_count',U),
      ('clock',U*8),('time_target',U*5),('songs',SongBus),('presence',Presence)]
