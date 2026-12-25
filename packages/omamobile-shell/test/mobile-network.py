# SPDX-License-Identifier: MIT
"""omamobile-mobile-network (the Mobile network page's backend) against
made-up sitd states and settings: the view it prints, "No modem" without
the stack, and that changes go to the right commands. Run by test/all."""
import importlib.machinery
import importlib.util
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

HERE = Path(__file__).resolve().parent
TOOL = HERE.parent / 'bin' / 'omamobile-mobile-network'
loader = importlib.machinery.SourceFileLoader('omamobile_mobile_network', str(TOOL))
spec = importlib.util.spec_from_loader('omamobile_mobile_network', loader)
mn = importlib.util.module_from_spec(spec)
loader.exec_module(mn)

CONF = dict(apn='auto', attach_apn='auto', roaming=True)


def state(**modem):
    base = dict(stage='running', registration='home', tech='LTE', operator='Example', plmn='00101',
                operator_name='Example', voice=True, sms=True, data=True,
                sim=dict(state='ready', pin_retries=3, puk_retries=10, pin_lock='off'),
                apn=dict(value='internet.example', source='carrier-database', attach='internet.example',
                         attach_source='same'), data_available=True)
    base.update(modem)
    return dict(modem=base, calls=[], sms=dict(unread=0))


class Describe(unittest.TestCase):
    def test_registered(self):
        v = mn.describe(True, state(), CONF, True)
        self.assertEqual((v['carrier'], v['registration'], v['tech'], v['signal']), ('Example', 'home', 'LTE', -1))
        self.assertEqual(v['data'], dict(enabled=True, up=True, available=True))
        self.assertEqual(v['apn'], dict(in_use='internet.example', source='carrier-database', configured='auto',
                                        attach_in_use='internet.example', attach_source='same',
                                        attach_configured='auto'))
        self.assertEqual(v['sim'], dict(state='ready', pin_lock='off'))
        self.assertEqual(v['roaming'], dict(now=False, allowed=True))

    def test_no_stack_and_not_running(self):
        self.assertFalse(mn.describe(False, None, CONF, False)['installed'])
        v = mn.describe(True, None, CONF, False)
        self.assertEqual((v['installed'], v['running']), (True, False))

    def test_signal_from_modemmanager_only_when_recent(self):
        self.assertEqual(mn.describe(True, state(), CONF, True, dict(SignalQuality=(70, True)))['signal'], 70)
        self.assertEqual(mn.describe(True, state(), CONF, True, dict(SignalQuality=(70, False)))['signal'], -1)

    def test_unregistered_shows_no_carrier_and_no_apn_means_unavailable(self):
        v = mn.describe(True, state(registration='searching', data=False, data_available=False,
                                    apn=dict(value='', source='none')), dict(apn='auto', attach_apn='auto', roaming=False), False)
        self.assertEqual((v['carrier'], v['tech'], v['data']['available'], v['roaming']['allowed']),
                         ('', '', False, False))

    def test_modem_switch(self):
        self.assertIsNone(mn.describe(True, None, CONF, False)['modem'])
        sw = dict(available=True, enabled=False, running=True, started=True, provisioned=True,
                  sleep_blocked=True, restart_needed=True, extra='x')
        want = dict(sw)
        del want['extra']
        self.assertEqual(mn.describe(True, state(), CONF, True, switch=sw)['modem'], want)
        # An older helper without "available": the page hides the switch.
        self.assertFalse(mn.describe(True, state(), CONF, True, switch=dict(enabled=True))['modem']['available'])

    def test_no_identifiers_in_the_view(self):
        text = json.dumps(mn.describe(True, state(), CONF, True))
        self.assertNotIn('00101', text)
        self.assertNotIn('retries', text)


class Cli(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        d = Path(self.dir.name)
        (d / 'run').mkdir()
        (d / 'bin').mkdir()
        self.log = d / 'log'
        for name in ('systemctl', 'pkexec', 'omamobile-sit'):
            fake = d / 'bin' / name
            fake.write_text(f'#!/bin/sh\necho "{name} $*" >> "{self.log}"\n'
                            + ('exit 1\n' if name == 'systemctl' else ''))
            fake.chmod(0o755)
        self.helper = d / 'omamobile-sit-config'
        self.helper.write_text('#!/bin/sh\n')
        self.helper.chmod(0o755)
        (d / 'modem-sit.conf').write_text('[network]\napn = internet.example\n[data]\nroaming = no\n')
        self.switch = d / 'omamobile-modem-switch'
        self.switch.write_text('#!/bin/sh\n[ "$1" = status ] && echo \'{"available": true, "enabled": false, '
                               '"running": false, "started": false, "provisioned": true, "sleep_blocked": false, '
                               '"restart_needed": false}\'\n')
        self.switch.chmod(0o755)
        self.env = dict(os.environ, OMAMOBILE_SIT_RUN=str(d / 'run'), OMAMOBILE_SIT_CONFIG=str(d / 'modem-sit.conf'),
                        OMAMOBILE_SIT_CONFIG_HELPER=str(self.helper), OMAMOBILE_MM='none',
                        OMAMOBILE_MODEM_SWITCH=str(self.switch), PATH=str(d / 'bin'))
        self.d = d

    def tearDown(self):
        self.dir.cleanup()

    def run_tool(self, *args):
        return subprocess.run([sys.executable, str(TOOL), *args], env=self.env, capture_output=True,
                              text=True, timeout=20)

    def test_status(self):
        (self.d / 'run' / 'state.json').write_text(json.dumps(state()))
        v = json.loads(self.run_tool('status').stdout)
        self.assertEqual((v['installed'], v['running'], v['data']['enabled']), (True, True, False))
        self.assertEqual((v['apn']['configured'], v['roaming']['allowed']), ('internet.example', False))
        self.assertEqual((v['modem']['enabled'], v['modem']['provisioned']), (False, True))
        self.switch.unlink()
        self.assertIsNone(json.loads(self.run_tool('status').stdout)['modem'])

    def test_settings_that_are_not_text_still_give_a_status(self):
        (self.d / 'modem-sit.conf').write_bytes(b'[network]\napn = \xff\xfe\n')
        r = self.run_tool('status')
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(json.loads(r.stdout)['apn']['configured'], 'auto')

    def test_not_installed(self):
        self.helper.unlink()
        v = json.loads(self.run_tool('status').stdout)
        self.assertFalse(v['installed'])

    def test_changes(self):
        if os.geteuid() == 0:
            self.skipTest('runs the helper directly as root')
        self.run_tool('data', 'on')
        self.run_tool('roaming', 'off')
        self.run_tool('apn', 'internet.example')
        self.run_tool('attach-apn', 'ims')
        self.run_tool('modem', 'off')
        self.run_tool('modem', 'on')
        self.assertEqual(self.log.read_text().splitlines(), [
            'omamobile-sit data on',
            f'pkexec {self.helper} set roaming off',
            f'pkexec {self.helper} set apn internet.example',
            f'pkexec {self.helper} set attach_apn ims',
            f'pkexec {self.switch} off',
            f'pkexec {self.switch} on'])
        self.assertEqual(self.run_tool('data', 'maybe').returncode, 2)
        self.assertEqual(self.run_tool('modem', 'restart').returncode, 2)


class NetworkManager(unittest.TestCase):
    """A phone without the sit stack: ModemManager's modem, NetworkManager's
    connection."""

    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.d = d = Path(self.dir.name)
        (d / 'bin').mkdir()
        self.log = d / 'log'
        nmcli = d / 'bin' / 'nmcli'
        nmcli.write_text(f'''#!/bin/sh
case "$*" in
  "-t -f UUID,TYPE,ACTIVE,AUTOCONNECT,STATE connection show") echo "w1:802-11-wireless:yes:yes:activated"; [ -z "$GSM" ] || echo "g1:gsm:$GSM" ;;
  "-t -f gsm.apn,gsm.home-only connection show g1") printf 'gsm.apn:%s\\ngsm.home-only:yes\\n' "${{HAVE_APN:-internet.example}}" ;;
  *) echo "$*" >> "{self.log}"; exit "${{NM_RC:-0}}" ;;
esac
''')
        nmcli.chmod(0o755)
        self.hook = d / 'omamobile-sim-apn'
        self.hook.write_text('#!/bin/sh\n[ "$1 $2" = "99920 Brand" ] && printf "internet.example\\tu\\tp\\n"\n')
        self.hook.chmod(0o755)
        self.env = dict(os.environ, OMAMOBILE_SIT_RUN=str(d), OMAMOBILE_SIT_CONFIG=str(d / 'none'),
                        OMAMOBILE_SIT_CONFIG_HELPER=str(d / 'none'), OMAMOBILE_MODEM_SWITCH=str(d / 'none'),
                        OMAMOBILE_SIM_APN=str(self.hook), OMAMOBILE_MM_JSON=str(d / 'mm.json'),
                        PATH=f'{d}/bin:/usr/bin:/bin', GSM='yes:yes:activated')
        self.modem()

    def tearDown(self):
        self.dir.cleanup()

    def modem(self, gpp=None, **modem):
        base = dict(State=11, StateFailedReason=0, UnlockRequired=3, SignalQuality=[55, True],
                    AccessTechnologies=1 << 14)
        (self.d / 'mm.json').write_text(json.dumps(dict(
            modem=dict(base, **modem), gpp=dict(dict(OperatorName='3', RegistrationState=1, EnabledFacilityLocks=2), **(gpp or {})),
            sim=dict(OperatorIdentifier='99920', OperatorName='Brand', Imsi='999200000000001'))))

    def run_tool(self, *args, **env):
        self.log.write_text('')
        r = subprocess.run([sys.executable, str(TOOL), *args], env=dict(self.env, **env), capture_output=True,
                           text=True, timeout=20)
        return r, self.log.read_text().splitlines()

    def test_status(self):
        out = self.run_tool('status')[0].stdout
        v = json.loads(out)
        self.assertEqual((v['installed'], v['running'], v['carrier'], v['registration'], v['tech'], v['signal']),
                         (True, True, '3', 'home', 'LTE', 55))
        self.assertEqual(v['data'], dict(enabled=True, up=True, available=True))
        self.assertEqual(v['roaming'], dict(now=False, allowed=False))
        self.assertEqual((v['apn']['in_use'], v['apn']['source'], v['apn']['configured']),
                         ('internet.example', 'carrier-database', 'auto'))
        self.assertEqual(v['sim'], dict(state='ready', pin_lock='off'))
        self.assertNotIn('99920', out)
        v = json.loads(self.run_tool('status', HAVE_APN='mine.example')[0].stdout)
        self.assertEqual((v['apn']['source'], v['apn']['configured']), ('manual', 'mine.example'))

    def test_sim_trouble(self):
        self.modem(State=-1, StateFailedReason=2)
        self.assertEqual(json.loads(self.run_tool('status')[0].stdout)['sim']['state'], 'absent')
        self.assertIn('data_status=No SIM', self.run_tool('tile')[0].stdout)
        self.modem(State=2, UnlockRequired=2, gpp=dict(EnabledFacilityLocks=1))
        self.assertEqual(json.loads(self.run_tool('status')[0].stdout)['sim'], dict(state='pin', pin_lock='on'))

    def test_tile(self):
        self.assertEqual(self.run_tool('tile')[0].stdout, 'data=on\ndata_signal=55\ndata_status=3 LTE\n')
        self.assertIn('data_status=Connecting', self.run_tool('tile', GSM='yes:yes:activating')[0].stdout)
        self.assertIn('data=off', self.run_tool('tile', GSM='no:no:')[0].stdout)
        self.assertIn('data_status=No APN', self.run_tool('tile', GSM='')[0].stdout)
        self.modem(State=7, gpp=dict(RegistrationState=2))
        self.assertIn('data_signal=-1\ndata_status=No signal', self.run_tool('tile')[0].stdout)
        self.modem(SignalQuality=[0, False], gpp=dict(OperatorName='99920'))
        self.assertEqual(self.run_tool('tile')[0].stdout, 'data=on\ndata_signal=0\ndata_status=LTE\n')
        (self.d / 'mm.json').unlink()
        self.assertEqual(self.run_tool('tile')[0].stdout, '')

    def test_card(self):
        v = json.loads(self.run_tool('card')[0].stdout)['modem']
        self.assertEqual((v['present'], v['radio'], v['registration'], v['operator_name'], v['tech'], v['signal'],
                          v['data'], v['data_on'], v['voice']), (True, 'on', 'home', '3', 'LTE', 55, True, True, None))
        self.modem(State=3, gpp=dict(RegistrationState=0))
        v = json.loads(self.run_tool('card', GSM='no:no:')[0].stdout)['modem']
        self.assertEqual((v['radio'], v['data_on']), ('off', False))
        (self.d / 'mm.json').unlink()
        self.assertEqual(json.loads(self.run_tool('card')[0].stdout), dict(modem={}))

    def test_data(self):
        self.assertEqual(self.run_tool('data', 'off')[1],
                         ['connection modify g1 connection.autoconnect no', '-w 10 connection down g1'])
        self.assertEqual(self.run_tool('data', 'on', GSM='no:no:')[1],
                         ['connection modify g1 connection.autoconnect yes', '-w 0 connection up g1'])
        r, log = self.run_tool('data', 'on', GSM='')
        self.assertEqual((r.returncode, log), (1, []))
        self.assertNotEqual(self.run_tool('data', 'off', NM_RC='4')[0].returncode, 0)

    def test_roaming(self):
        # At home, allowing it leaves the connection alone
        self.assertEqual(self.run_tool('roaming', 'on')[1], ['connection modify g1 gsm.home-only no'])
        self.assertEqual(self.run_tool('roaming', 'off')[1],
                         ['connection modify g1 gsm.home-only yes', '-w 10 connection down g1', '-w 0 connection up g1'])
        self.modem(gpp=dict(RegistrationState=5))
        self.assertEqual(len(self.run_tool('roaming', 'on')[1]), 3)
        self.assertEqual(len(self.run_tool('roaming', 'on', GSM='no:yes:')[1]), 1)

    def test_apn(self):
        self.assertEqual(self.run_tool('apn', 'auto')[1][0],
                         'connection modify g1 gsm.apn internet.example gsm.username u gsm.password p gsm.sim-operator-id 99920')
        self.assertEqual(self.run_tool('apn', 'mine.example')[1][0],
                         'connection modify g1 gsm.apn mine.example gsm.username  gsm.password  gsm.sim-operator-id 99920')
        self.assertTrue(self.run_tool('apn', 'mine.example', GSM='')[1][0].startswith(
            "-w 0 connection add type gsm ifname * con-name Mobile data gsm.apn mine.example"))
        for bad in ('a b', 'x;y', '-f' * 60, ''):
            r, log = self.run_tool('apn', bad)
            self.assertEqual((r.returncode, log), (1, []), bad)
        self.hook.unlink()
        self.assertEqual(self.run_tool('apn', 'auto')[0].returncode, 1)
        self.assertEqual(self.run_tool('attach-apn', 'ims')[0].returncode, 1)

    def test_no_modem_at_all(self):
        (self.d / 'mm.json').unlink()
        self.assertFalse(json.loads(self.run_tool('status')[0].stdout)['installed'])
        r, log = self.run_tool('data', 'on')
        self.assertEqual((r.returncode, r.stderr.strip(), log), (1, 'omamobile-mobile-network: no modem', []))


if __name__ == '__main__':
    unittest.main()
