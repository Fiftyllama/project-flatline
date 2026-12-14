"""Patient state: per-limb wounds, conditions, blood, pain, chem doses, revival window."""


class Patient:
    FIGHTING = "fighting"
    SELF_AID = "self_aid"            # light wound, bandaged in place
    DOWNED = "downed"                # living casualty at the frontline, awaiting corpsman
    ARRESTED = "arrested"            # cardiac arrest: revival window ticking
    FIELD_TREAT = "field_treat"      # under corpsman hands (stabilize / bag / field revive)
    TRANSPORT = "transport"          # moving to the rear line (stabilized-alive or bagged-dead)
    REAR_QUEUE = "rear_queue"        # waiting for a doctor
    REAR_TREAT = "rear_treat"        # under doctor hands (surgery or revive)
    WALKBACK = "walkback"            # treated/revived, walking back to the line
    PERMADEAD = "permadead"          # window expired / triaged out / lost cause

    ALL_STATES = {FIGHTING, SELF_AID, DOWNED, ARRESTED, FIELD_TREAT,
                  TRANSPORT, REAR_QUEUE, REAR_TREAT, WALKBACK, PERMADEAD}

    def __init__(self, pid: int):
        self.id = pid
        self.epoch = 0               # bumped on every state change; invalidates stale events
        self.state = self.FIGHTING
        self.dead = False
        self.terminal = False
        self.permadeath_cause = None
        self.severity_class = None
        self.n_casualties = 0
        # wound picture
        self.wounds = []             # {type, region, tier, damage, bleeding, treated}
        self.conditions = {}         # condition id -> True
        self.dose_units = {}         # drug id -> units administered (scanner-visible)
        self.splinted = False
        self.shrapnel_yanked = False
        # physiology
        self.blood = 5000.0
        self.bleed_rate = 0.0
        self.pain_tier = 0
        # revival window (absolute end time while dead)
        self.window_len = None
        self.window_end = None
        # bookkeeping
        self.rear_arrival = None
        self.service_kind = None      # "corpsman" / "doctor" while under hands
        self.service_start = None

    def set_state(self, state):
        self.epoch += 1
        self.state = state

    def add_condition(self, cid):
        self.conditions[cid] = True

    def remove_condition(self, cid):
        self.conditions.pop(cid, None)

    @property
    def alive(self):
        return not self.dead
